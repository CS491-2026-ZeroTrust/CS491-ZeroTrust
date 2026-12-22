#include "Backend.hpp"

#include <QDir>
#include <QFile>
#include <QNetworkInterface>
#include <QQmlEngine>

#include <algorithm>
#include <stdexcept>
#include <system_error>

using namespace std::chrono_literals;

namespace {
constexpr std::uint16_t textMessage = 1; // application message type, same as in tests/nettest.cpp
constexpr auto pollInterval = 30ms;
constexpr auto onlineInterval = 500ms;
constexpr auto scanInterval = 2s;        // while the add-peer dialog is open
constexpr auto backgroundInterval = 15s; // otherwise: finds paired peers that moved or came back
constexpr auto discoveredLifetime = 10s;
constexpr std::size_t maxDiscovered = 256;

QString to_hex(const UID& uid) {
	return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(uid.data()), uid.size()).toHex());
}

std::optional<UID> from_hex(const QString& text) {
	const QByteArray raw = QByteArray::fromHex(text.toLatin1());
	UID uid{};
	if (raw.size() != static_cast<qsizetype>(uid.size())) return std::nullopt;
	std::copy(raw.begin(), raw.end(), uid.begin());
	return uid;
}

// Names come from unauthenticated packets: drop control and text-direction characters
QString clean_name(const std::string& raw) {
	QString out;
	for (const char32_t c : QString::fromStdString(raw).toUcs4())
		if (QChar::isPrint(c)) out += QString::fromUcs4(&c, 1);
	return out.simplified();
}
} // namespace

// ---------------------------------------------------------------- PeerListModel

int PeerListModel::rowCount(const QModelIndex& parent) const {
	return parent.isValid() ? 0 : static_cast<int>(peers_.size());
}

QVariant PeerListModel::data(const QModelIndex& index, int role) const {
	if (!checkIndex(index, CheckIndexOption::IndexIsValid)) return {};
	const Peer& p = peers_[index.row()];
	switch (role) {
	case UidRole: return to_hex(p.uid);
	case NameRole: return p.name;
	case AddressRole: return p.address;
	case OnlineRole: return p.online;
	case PairedRole: return p.paired;
	default: return {};
	}
}

QHash<int, QByteArray> PeerListModel::roleNames() const {
	return {{UidRole, "uid"}, {NameRole, "name"}, {AddressRole, "address"}, {OnlineRole, "online"}, {PairedRole, "paired"}};
}

const PeerListModel::Peer* PeerListModel::find(const UID& uid) const {
	const auto it = std::ranges::find(peers_, uid, &Peer::uid);
	return it == peers_.end() ? nullptr : &*it;
}

void PeerListModel::upsert(const Peer& peer) {
	const auto it = std::ranges::find(peers_, peer.uid, &Peer::uid);
	const int row = static_cast<int>(it - peers_.begin());
	if (it == peers_.end()) {
		beginInsertRows({}, row, row);
		peers_.push_back(peer);
		endInsertRows();
	} else {
		*it = peer;
		emit dataChanged(index(row), index(row));
	}
}

void PeerListModel::set_online(int row, bool online) {
	if (peers_[row].online == online) return;
	peers_[row].online = online;
	emit dataChanged(index(row), index(row), {OnlineRole});
}

void PeerListModel::remove_older_than(std::chrono::steady_clock::time_point limit) {
	for (int row = rowCount() - 1; row >= 0; --row) {
		if (peers_[row].last_seen >= limit) continue;
		beginRemoveRows({}, row, row);
		peers_.erase(peers_.begin() + row);
		endRemoveRows();
	}
}

// ---------------------------------------------------------------- MessageListModel

int MessageListModel::rowCount(const QModelIndex& parent) const {
	return parent.isValid() ? 0 : static_cast<int>(messages_.size());
}

QVariant MessageListModel::data(const QModelIndex& index, int role) const {
	if (!checkIndex(index, CheckIndexOption::IndexIsValid)) return {};
	const Message& m = messages_[index.row()];
	switch (role) {
	case TextRole: return m.text;
	case IsMineRole: return m.mine;
	case StatusRole: return m.status;
	default: return {};
	}
}

QHash<int, QByteArray> MessageListModel::roleNames() const {
	return {{TextRole, "text"}, {IsMineRole, "isMine"}, {StatusRole, "status"}};
}

void MessageListModel::add(Message message) {
	beginInsertRows({}, rowCount(), rowCount());
	messages_.push_back(std::move(message));
	endInsertRows();
}

void MessageListModel::add_received(const QString& text) {
	add({text, false, {}, std::nullopt});
}

void MessageListModel::add_sent(const QString& text, std::optional<std::uint64_t> id) {
	add({text, true, id ? QStringLiteral("sending") : QStringLiteral("failed"), id});
}

void MessageListModel::set_result(std::uint64_t id, bool delivered) {
	const auto it = std::ranges::find(messages_, std::optional(id), &Message::id);
	if (it == messages_.end()) return;
	it->status = delivered ? QStringLiteral("delivered") : QStringLiteral("failed");
	const QModelIndex changed = index(static_cast<int>(it - messages_.begin()));
	emit dataChanged(changed, changed, {StatusRole});
}

// ---------------------------------------------------------------- Backend

Backend::Backend(const Options& options, QObject* parent)
	: QObject(parent), name_(clean_name(options.name.toStdString())), port_(options.port) {
	try {
		start(options);
	} catch (const std::exception& e) { // unreadable key, no network, ...
		channel_.reset();
		net_.reset();
		startup_error_ = QString::fromLocal8Bit(e.what());
	}
}

void Backend::start(const Options& options) {
	const QDir dir(options.data_dir);
	if (!dir.mkpath(QStringLiteral("."))) throw std::runtime_error("Cannot create the data directory");
	QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

	// Two instances with one identity would overwrite each other's list of trusted peers
	lock_ = std::make_unique<QLockFile>(dir.filePath(QStringLiteral("lock")));
	lock_->setStaleLockTime(0);
	if (!lock_->tryLock()) throw std::runtime_error("ZeroTrust is already running with this data directory");

	const auto path = [&](const char* file) {
		return QFile::encodeName(dir.filePath(QString::fromLatin1(file))).toStdString();
	};
	identity_ = std::make_unique<crypto::Identity>(crypto::Identity::load_or_create(path("identity.key")));
	user_id_ = to_hex(identity_->uid());

	NetworkManager::Config cfg;
	cfg.self = identity_->uid();
	cfg.name = name_.toStdString();
	cfg.port = port_;
	try {
		net_ = std::make_unique<NetworkManager>(cfg);
	} catch (const std::system_error&) {
		// Port taken, e.g. by another user. Any port works: our probes tell others where we are.
		cfg.port = 0;
		net_ = std::make_unique<NetworkManager>(cfg);
	}
	channel_ = std::make_unique<SecureChannel>(*net_, *identity_, path("trusted.peers"));

	names_ = std::make_unique<QSettings>(dir.filePath(QStringLiteral("names.ini")), QSettings::IniFormat);
	for (const UID& uid : channel_->paired_peers()) {
		const QString hex = to_hex(uid);
		users_.upsert({.uid = uid, .name = names_->value(hex, hex.left(8)).toString(), .paired = true});
	}

	channel_->on_discovered([this](const Discovered& d) {
		const auto* user = users_.find(d.uid);
		if (!discovered_.find(d.uid) && discovered_.peers().size() >= maxDiscovered) return;
		QString name = user ? user->name : clean_name(d.name);
		if (name.isEmpty()) name = tr("Unnamed device");
		discovered_.upsert({d.uid, name, QString::fromStdString(d.ipv4), true, user != nullptr,
		                    std::chrono::steady_clock::now()});
	});
	channel_->on_code([this](const UID& uid, const std::string& code) {
		pairing_uid_ = to_hex(uid);
		pairing_name_ = name_of(uid);
		pairing_code_ = QString::fromStdString(code);
		pairing_initiator_ = pairing_state_ == u"connecting";
		pairing_attempts_left_ = maxCodeAttempts;
		set_pairing(pairing_initiator_ ? QStringLiteral("enter") : QStringLiteral("code"));
	});
	channel_->on_paired([this](const UID& uid, bool ok) { handle_paired(uid, ok); });
	channel_->on_message([this](Delivery d) { handle_message(std::move(d)); });
	channel_->on_receipt([this](const Receipt& r) { conversation(r.to).set_result(r.id.sequence, r.accepted); });

	connect(&poll_timer_, &QTimer::timeout, this, &Backend::poll);
	connect(&discover_timer_, &QTimer::timeout, this, &Backend::discover);
	connect(&online_timer_, &QTimer::timeout, this, &Backend::refresh_online);
	poll_timer_.start(pollInterval);
	discover_timer_.start(backgroundInterval);
	online_timer_.start(onlineInterval);
	discover();
}

void Backend::poll() {
	try {
		channel_->poll();
	} catch (const std::exception& e) {
		qWarning("Backend: %s", e.what());
	}
}

void Backend::refresh_online() {
	for (int row = 0; row < users_.rowCount(); ++row)
		users_.set_online(row, net_->peer_alive(users_.peers()[row].uid));
}

// ---------------------------------------------------------------- discovery

void Backend::discover() {
	if (scanning_) discovered_.remove_older_than(std::chrono::steady_clock::now() - discoveredLifetime);
	net_->discover("255.255.255.255", port_);
	// The OS sends the line above out of one interface only, so address the other networks explicitly
	for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
		const auto flags = iface.flags();
		if (!flags.testFlag(QNetworkInterface::IsRunning) || !flags.testFlag(QNetworkInterface::CanBroadcast)) continue;
		for (const QNetworkAddressEntry& entry : iface.addressEntries())
			if (entry.broadcast().protocol() == QAbstractSocket::IPv4Protocol)
				net_->discover(entry.broadcast().toString().toStdString(), port_);
	}
}

void Backend::startScan() {
	if (!channel_) return;
	scanning_ = true;
	discover_timer_.start(scanInterval);
	discover();
}

void Backend::stopScan() {
	if (!channel_) return;
	scanning_ = false;
	discover_timer_.start(backgroundInterval);
}

void Backend::probe(const QString& address) {
	if (!channel_) return;
	const QStringList parts = address.trimmed().split(u':');
	const std::uint16_t port = parts.size() > 1 ? parts[1].toUShort() : 0;
	net_->discover(parts[0].toStdString(), port ? port : port_); // ignores invalid addresses
}

// ---------------------------------------------------------------- pairing

QString Backend::name_of(const UID& uid) const {
	if (const auto* user = users_.find(uid)) return user->name;
	if (const auto* found = discovered_.find(uid)) return found->name;
	return to_hex(uid).left(8);
}

void Backend::set_pairing(const QString& state) {
	pairing_state_ = state;
	if (state != u"code" && state != u"enter") pairing_code_.clear();
	emit pairingChanged();
}

void Backend::startPairing(const QString& uid_text) {
	const auto uid = from_hex(uid_text);
	if (!channel_ || !uid || pairing_state_ != u"idle") return;
	pairing_uid_ = uid_text;
	pairing_name_ = name_of(*uid);
	set_pairing(channel_->start_pairing(*uid) ? QStringLiteral("connecting") : QStringLiteral("failed"));
}

void Backend::submitCode(const QString& code) {
	if (pairing_state_ != u"enter") return;
	QString digits = code;
	if (digits.remove(u' ') == pairing_code_) return accept_pairing();
	// Leave room for typos. If someone is intercepting, the right code never comes up.
	--pairing_attempts_left_;
	emit pairingChanged();
	if (pairing_attempts_left_ == 0) channel_->cancel_pairing(); // reports the failure through on_paired
}

void Backend::confirmPairing() {
	if (pairing_state_ == u"code") accept_pairing();
}

void Backend::accept_pairing() {
	set_pairing(QStringLiteral("confirming")); // first: confirm_pairing() may finish right away
	try {
		channel_->confirm_pairing(true);
	} catch (const std::exception& e) { // could not save the peer
		qWarning("Backend: %s", e.what());
		channel_->cancel_pairing();
	}
}

void Backend::rejectPairing() {
	if (pairing_state_ == u"idle") return;
	const bool active = pairing_state_ != u"failed";
	set_pairing(QStringLiteral("idle")); // first: we do not report our own cancellation as a failure
	if (active) channel_->cancel_pairing();
}

void Backend::handle_paired(const UID& uid, bool ok) {
	if (ok) {
		// The name is fixed from here on. Later announcements are unauthenticated and could imitate someone else.
		const QString hex = to_hex(uid), name = name_of(uid);
		names_->setValue(hex, name);
		users_.upsert({.uid = uid, .name = name, .online = net_->peer_alive(uid), .paired = true});
		if (const auto* found = discovered_.find(uid)) {
			auto updated = *found;
			updated.paired = true;
			discovered_.upsert(updated);
		}
	}
	// A request that failed before its code was shown is not the user's concern
	if (pairing_state_ != u"idle" && pairing_uid_ == to_hex(uid))
		set_pairing(ok ? QStringLiteral("idle") : QStringLiteral("failed"));
}

// ---------------------------------------------------------------- messaging

MessageListModel& Backend::conversation(const UID& uid) {
	auto& model = conversations_[uid];
	if (!model) {
		model = std::make_unique<MessageListModel>();
		QQmlEngine::setObjectOwnership(model.get(), QQmlEngine::CppOwnership);
	}
	return *model;
}

MessageListModel* Backend::messagesFor(bool isGroup, const QString& chatId) {
	const auto uid = from_hex(chatId);
	return isGroup || !uid ? nullptr : &conversation(*uid);
}

void Backend::sendMessage(bool isGroup, const QString& chatId, const QString& text) {
	const auto uid = from_hex(chatId);
	if (!channel_ || isGroup || !uid || text.isEmpty()) return;
	conversation(*uid).add_sent(text, channel_->send(*uid, textMessage, crypto::to_bytes(text.toStdString())));
}

void Backend::handle_message(Delivery d) {
	if (d.type() != textMessage) return d.nack(); // from a newer version; tell the sender we could not take it
	const auto& bytes = d.data();
	conversation(d.from()).add_received(
		QString::fromUtf8(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size())));
	d.ack();
}
