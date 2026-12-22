// Bridges SecureChannel to the QML UI (context property `backend`).
// Everything runs on the GUI thread: a timer calls SecureChannel::poll().
#ifndef BACKEND_HPP
#define BACKEND_HPP

#include "SecureChannel.hpp"

#include <QAbstractListModel>
#include <QLockFile>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>

#include <chrono>
#include <map>
#include <memory>
#include <vector>

// Used for both the paired peers (sidebar) and the devices found by discovery (add-peer dialog)
class PeerListModel : public QAbstractListModel {
	Q_OBJECT
public:
	struct Peer {
		UID uid{};
		QString name;
		QString address;
		bool online = false;
		bool paired = false;
		std::chrono::steady_clock::time_point last_seen{};
	};
	enum Role { UidRole = Qt::UserRole + 1, NameRole, AddressRole, OnlineRole, PairedRole };

	using QAbstractListModel::QAbstractListModel;
	int rowCount(const QModelIndex& parent = {}) const override;
	QVariant data(const QModelIndex& index, int role) const override;
	QHash<int, QByteArray> roleNames() const override;

	const std::vector<Peer>& peers() const { return peers_; }
	const Peer* find(const UID& uid) const;
	void upsert(const Peer& peer);
	void set_online(int row, bool online);
	void remove_older_than(std::chrono::steady_clock::time_point limit);

private:
	std::vector<Peer> peers_;
};

// One conversation. Kept in memory only: nothing decrypted is written to disk.
class MessageListModel : public QAbstractListModel {
	Q_OBJECT
public:
	enum Role { TextRole = Qt::UserRole + 1, IsMineRole, StatusRole };

	using QAbstractListModel::QAbstractListModel;
	int rowCount(const QModelIndex& parent = {}) const override;
	QVariant data(const QModelIndex& index, int role) const override;
	QHash<int, QByteArray> roleNames() const override;

	void add_received(const QString& text);
	void add_sent(const QString& text, std::optional<std::uint64_t> id); // nullopt = could not be queued
	void set_result(std::uint64_t id, bool delivered);

private:
	struct Message {
		QString text;
		bool mine;
		QString status; // "sending", "delivered", "failed"; empty for received messages
		std::optional<std::uint64_t> id;
	};
	void add(Message message);
	std::vector<Message> messages_;
};

class Backend : public QObject {
	Q_OBJECT
	Q_PROPERTY(QString startupError READ startupError CONSTANT)
	Q_PROPERTY(QString deviceName READ deviceName CONSTANT)
	Q_PROPERTY(QString userId READ userId CONSTANT)
	Q_PROPERTY(PeerListModel* users READ users CONSTANT)
	Q_PROPERTY(PeerListModel* discovered READ discovered CONSTANT)

	// Started here: "idle" -> "connecting" -> "enter"   -> "confirming" -> "idle" or "failed"
	// Started by the other device:  "idle" -> "code"    -> "confirming" -> "idle" or "failed"
	// In "code" we show the code; in "enter" the user types what the other device shows.
	Q_PROPERTY(QString pairingState READ pairingState NOTIFY pairingChanged)
	Q_PROPERTY(QString pairingName READ pairingName NOTIFY pairingChanged)
	Q_PROPERTY(QString pairingUid READ pairingUid NOTIFY pairingChanged)
	Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY pairingChanged) // only set in "code"
	Q_PROPERTY(bool pairingInitiator READ pairingInitiator NOTIFY pairingChanged)
	Q_PROPERTY(int pairingAttemptsLeft READ pairingAttemptsLeft NOTIFY pairingChanged)

public:
	struct Options {
		QString data_dir; // identity key, trusted peers and their names
		QString name;     // shown to other devices
		std::uint16_t port = 47800;
	};

	explicit Backend(const Options& options, QObject* parent = nullptr);

	QString startupError() const { return startup_error_; } // empty = running
	QString deviceName() const { return name_; }
	QString userId() const { return user_id_; }
	PeerListModel* users() { return &users_; }
	PeerListModel* discovered() { return &discovered_; }
	QString pairingState() const { return pairing_state_; }
	QString pairingName() const { return pairing_name_; }
	QString pairingUid() const { return pairing_uid_; }
	// Never hand the code to the UI of the device that has to type it
	QString pairingCode() const { return pairing_state_ == u"code" ? pairing_code_ : QString(); }
	bool pairingInitiator() const { return pairing_initiator_; }
	int pairingAttemptsLeft() const { return pairing_attempts_left_; }

	static constexpr int maxCodeAttempts = 3;

	// Look for devices frequently while the add-peer dialog is open
	Q_INVOKABLE void startScan();
	Q_INVOKABLE void stopScan();
	// Ask one address directly ("ip" or "ip:port"), for networks that block broadcast
	Q_INVOKABLE void probe(const QString& address);

	Q_INVOKABLE void startPairing(const QString& uid);
	Q_INVOKABLE void submitCode(const QString& code); // in "enter"
	Q_INVOKABLE void confirmPairing();                // in "code": the other device accepted our code
	Q_INVOKABLE void rejectPairing();  // decline, cancel, or dismiss a failure

	Q_INVOKABLE MessageListModel* messagesFor(bool isGroup, const QString& chatId);
	Q_INVOKABLE void sendMessage(bool isGroup, const QString& chatId, const QString& text);

signals:
	void pairingChanged();

private:
	void start(const Options& options);
	void poll();
	void discover();
	void refresh_online();
	void set_pairing(const QString& state);
	void accept_pairing();
	void handle_paired(const UID& uid, bool ok);
	void handle_message(Delivery delivery);
	QString name_of(const UID& uid) const;
	MessageListModel& conversation(const UID& uid);

	QString name_, user_id_, startup_error_;
	std::uint16_t port_;

	// destroyed bottom to top: the channel refers to the network and the identity
	std::unique_ptr<QLockFile> lock_;
	std::unique_ptr<QSettings> names_; // names of paired peers, by UID
	std::unique_ptr<crypto::Identity> identity_;
	std::unique_ptr<NetworkManager> net_;
	std::unique_ptr<SecureChannel> channel_;

	PeerListModel users_, discovered_;
	std::map<UID, std::unique_ptr<MessageListModel>> conversations_;
	QString pairing_state_ = QStringLiteral("idle"), pairing_name_, pairing_uid_, pairing_code_;
	bool pairing_initiator_ = false;
	int pairing_attempts_left_ = maxCodeAttempts;
	QTimer poll_timer_, discover_timer_, online_timer_;
	bool scanning_ = false;
};

#endif
