#include "SecureChannel.hpp"

#include <cstdio>
#include <stdexcept>

using crypto::Bytes;
using crypto::Secret;
using crypto::View;
using crypto::pack;
using crypto::to_bytes;
using crypto::unpack;

namespace {
constexpr std::chrono::minutes pairingTimeout{2};
constexpr std::chrono::seconds welcomeTimeout{10};
constexpr std::chrono::seconds retryDelay{5};
constexpr std::chrono::hours rekeyAfter{1};
constexpr std::size_t maxSeen = 256;

Bytes counter_bytes(std::uint64_t counter) {
	Bytes out(8);
	for (int i = 0; i < 8; ++i) out[i] = static_cast<std::uint8_t>(counter >> (56 - 8 * i));
	return out;
}

// Proof that the holder of the session accepted message `number`
Bytes ack_proof(const Secret& ack_key, const Bytes& session_id, const Bytes& number) {
	return crypto::mac(ack_key, pack({session_id, number}));
}
} // namespace

SecureChannel::SecureChannel(NetworkManager& net, const crypto::Identity& identity, const std::string& trust_path)
	: net_(net), me_(identity), trust_(trust_path) {
	if (net.self() != identity.uid()) throw std::invalid_argument("NetworkManager UID does not match identity");
	net_.on_message([this](Delivery d) { handle(std::move(d)); });
	net_.on_receipt([this](const Receipt& r) { handle_receipt(r); });
	net_.on_discovered([this](const Discovered& found) {
		if (seen_.size() >= maxSeen && !seen_.contains(found.uid)) seen_.clear();
		seen_[found.uid] = found;
		// The address is only a hint. Identity is proven later by signatures and keys.
		if (is_paired(found.uid)) net_.add_peer(found.uid, found.ipv4, found.port);
		if (on_found_) on_found_(found);
	});
}

SecureChannel::~SecureChannel() {
	net_.on_message(nullptr);
	net_.on_receipt(nullptr);
	net_.on_discovered(nullptr);
}

void SecureChannel::poll(std::chrono::milliseconds wait) {
	net_.poll(wait);
	tick();
}

std::uint64_t SecureChannel::transmit(const UID& to, Msg kind, View body) {
	return net_.send(to, static_cast<std::uint16_t>(kind), body).sequence;
}

// Rule: only an authenticated, new Data message is ever ACKed
// Everything else is discard()ed (received, don't retry) or nack()ed (refused)
void SecureChannel::handle(Delivery d) {
	const Msg kind = static_cast<Msg>(d.type());
	try {
		switch (kind) {
		case Msg::Data: handle_data(std::move(d)); return;
		case Msg::Hello: handle_hello(d); return;
		case Msg::Welcome: d.discard(); handle_welcome(d.from(), d.data()); return;
		default: d.discard(); handle_pairing(kind, d.from(), d.data()); return;
		}
	} catch (const std::exception& e) { // e.g. Botan rejecting a malformed key
		d.discard();                    // no effect if already answered or moved away
		std::fprintf(stderr, "SecureChannel: bad message: %s\n", e.what());
	}
}

// ---------------------------------------------------------------- pairing
//
//  I -> R  Commit  H(pkI, kemPk, nI)          I is now locked in
//  R -> I  Key     pkR, nR                     R chooses without knowing I's values
//  I -> R  Reveal  pkI, kemPk, nI              R checks the commitment
//  R -> I  Encaps  ct, sigR(T), tagR
//  I -> R  Finish  sigI(T), tagI               both now show the code
//  both    Accept  tag("accept")               after the human says the codes match

bool SecureChannel::start_pairing(const UID& peer) {
	const auto found = seen_.find(peer);
	if (pairing_ || found == seen_.end() || peer == me_.uid()) return false;
	net_.add_peer(peer, found->second.ipv4, found->second.port);

	Pairing p;
	p.peer = peer;
	p.initiator = true;
	p.expect = Msg::Key;
	p.id = crypto::random_bytes(16);
	p.nonce_i = crypto::random_bytes(32);
	p.kem = std::make_unique<crypto::KemKey>();
	p.kem_pk = p.kem->public_key();
	p.deadline = Clock::now() + pairingTimeout;
	const Bytes commitment = crypto::sha256(pack({to_bytes("commit"), p.id, me_.public_key(), p.kem_pk, p.nonce_i}));
	transmit(peer, Msg::Commit, pack({p.id, commitment}));
	pairing_ = std::move(p);
	return true;
}

// Everything both sides must agree on. Signed by both identity keys.
Bytes SecureChannel::transcript() const {
	const Pairing& p = *pairing_;
	const Bytes& pk_i = p.initiator ? me_.public_key() : p.peer_pk;
	const Bytes& pk_r = p.initiator ? p.peer_pk : me_.public_key();
	return pack({to_bytes("pair"), p.id, pk_i, pk_r, p.kem_pk, p.nonce_i, p.nonce_r, p.ciphertext});
}

// The ciphertext is deliberately NOT in here: brute-force is a concern
// It is protected by the signatures and tags instead.
void SecureChannel::show_code() {
	Pairing& p = *pairing_;
	const Bytes& pk_i = p.initiator ? me_.public_key() : p.peer_pk;
	const Bytes& pk_r = p.initiator ? p.peer_pk : me_.public_key();
	const Bytes h = crypto::sha256(pack({to_bytes("sas"), p.id, pk_i, pk_r, p.kem_pk, p.nonce_i, p.nonce_r}));
	std::uint64_t n = 0;
	for (int i = 0; i < 8; ++i) n = n << 8 | h[i];
	char code[7];
	std::snprintf(code, sizeof code, "%06u", static_cast<unsigned>(n % 1000000));
	p.code_shown = true;
	p.expect = Msg::Accept;
	if (on_code_) on_code_(p.peer, code);
}

void SecureChannel::handle_pairing(Msg kind, const UID& from, View body) {
	if (kind == Msg::Commit) {
		const auto f = unpack(body, 2);
		const auto found = seen_.find(from);
		if (pairing_ || !f || found == seen_.end()) return; // busy, garbage, or unknown address
		net_.add_peer(from, found->second.ipv4, found->second.port);
		Pairing p;
		p.peer = from;
		p.expect = Msg::Reveal;
		p.id = (*f)[0];
		p.commitment = (*f)[1];
		p.nonce_r = crypto::random_bytes(32);
		p.deadline = Clock::now() + pairingTimeout;
		transmit(from, Msg::Key, pack({p.id, me_.public_key(), p.nonce_r}));
		pairing_ = std::move(p);
		return;
	}

	if (!pairing_ || from != pairing_->peer) return;
	Pairing& p = *pairing_;

	if (kind == Msg::Abort) {
		const auto f = unpack(body, 1);
		if (f && (*f)[0] == p.id) end_pairing(false, false);
		return;
	}
	if (kind != p.expect) return;

	const std::size_t count = kind == Msg::Reveal || kind == Msg::Encaps ? 4
	                        : kind == Msg::Key || kind == Msg::Finish ? 3 : 2;
	const auto f = unpack(body, count);
	if (!f || (*f)[0] != p.id) return;

	if (kind == Msg::Key) { // initiator
		p.peer_pk = (*f)[1];
		p.nonce_r = (*f)[2];
		if (crypto::uid_of(p.peer_pk) != p.peer) return end_pairing(false, true);
		p.expect = Msg::Encaps;
		transmit(from, Msg::Reveal, pack({p.id, me_.public_key(), p.kem_pk, p.nonce_i}));

	} else if (kind == Msg::Reveal) { // responder
		p.peer_pk = (*f)[1];
		p.kem_pk = (*f)[2];
		p.nonce_i = (*f)[3];
		const Bytes expected = crypto::sha256(pack({to_bytes("commit"), p.id, p.peer_pk, p.kem_pk, p.nonce_i}));
		if (expected != p.commitment || crypto::uid_of(p.peer_pk) != p.peer) return end_pairing(false, true);

		const auto enc = crypto::encapsulate(p.kem_pk);
		p.ciphertext = enc.ciphertext;
		const Bytes hash = crypto::sha256(transcript());
		p.my_mac_key = crypto::derive_key(enc.secret, hash, "pair responder");
		p.peer_mac_key = crypto::derive_key(enc.secret, hash, "pair initiator");
		p.expect = Msg::Finish;
		transmit(from, Msg::Encaps, pack({p.id, p.ciphertext, me_.sign(pack({to_bytes("pair R"), hash})),
		                                  crypto::mac(p.my_mac_key, hash)}));

	} else if (kind == Msg::Encaps) { // initiator
		p.ciphertext = (*f)[1];
		const Secret secret = p.kem->decapsulate(p.ciphertext);
		const Bytes hash = crypto::sha256(transcript());
		p.my_mac_key = crypto::derive_key(secret, hash, "pair initiator");
		p.peer_mac_key = crypto::derive_key(secret, hash, "pair responder");
		// The tag catches implicit rejection: a tampered ciphertext gives us a different secret
		if (!crypto::verify(p.peer_pk, pack({to_bytes("pair R"), hash}), (*f)[2]) ||
		    !crypto::mac_ok(p.peer_mac_key, hash, (*f)[3]))
			return end_pairing(false, true);
		transmit(from, Msg::Finish, pack({p.id, me_.sign(pack({to_bytes("pair I"), hash})),
		                                  crypto::mac(p.my_mac_key, hash)}));
		show_code();

	} else if (kind == Msg::Finish) { // responder
		const Bytes hash = crypto::sha256(transcript());
		if (!crypto::verify(p.peer_pk, pack({to_bytes("pair I"), hash}), (*f)[1]) ||
		    !crypto::mac_ok(p.peer_mac_key, hash, (*f)[2]))
			return end_pairing(false, true);
		show_code();

	} else if (kind == Msg::Accept) { // both
		if (!crypto::mac_ok(p.peer_mac_key, pack({to_bytes("accept"), transcript()}), (*f)[1]))
			return end_pairing(false, true);
		p.they_accept = true;
		finish_if_both_accepted();
	}
}

void SecureChannel::confirm_pairing(bool codes_match) {
	if (!pairing_ || !pairing_->code_shown || pairing_->we_accept) return;
	if (!codes_match) return end_pairing(false, true);
	Pairing& p = *pairing_;
	p.we_accept = true;
	transmit(p.peer, Msg::Accept, pack({p.id, crypto::mac(p.my_mac_key, pack({to_bytes("accept"), transcript()}))}));
	finish_if_both_accepted();
}

void SecureChannel::cancel_pairing() {
	if (pairing_) end_pairing(false, true);
}

void SecureChannel::finish_if_both_accepted() {
	if (!pairing_->we_accept || !pairing_->they_accept) return;
	trust_.add(pairing_->peer_pk);
	end_pairing(true, false);
}

void SecureChannel::end_pairing(bool ok, bool tell_peer) {
	const UID peer = pairing_->peer;
	if (tell_peer) transmit(peer, Msg::Abort, pack({pairing_->id}));
	pairing_.reset(); // destroys the Pairing and its secrets
	if (on_paired_) on_paired_(peer, ok);
}

void SecureChannel::unpair(const UID& peer) {
	trust_.remove(peer);
	in_.erase(peer);
	const auto it = out_.find(peer);
	if (it == out_.end()) return;
	const auto dropped = std::move(it->second.queue);
	out_.erase(it);
	for (const auto& item : dropped)
		if (on_rcpt_) on_rcpt_({{me_.uid(), item.id}, peer, false, false, {}});
}

// ---------------------------------------------------------------- sessions
//
//  A -> B  Hello    sid, ephemeral kemPk, sigA
//  B -> A  Welcome  sid, ct, sigB           key = HKDF(secret, hash of all of the above)
//  A -> B  Data     sid, counter, AES-GCM   the first one confirms the key to B

std::optional<std::uint64_t> SecureChannel::send(const UID& to, std::uint16_t type, View data) {
	if (!is_paired(to) || data.size() > maxPlaintext) return std::nullopt;
	Outbound& out = out_[to]; // creates the entry if missing
	const std::uint64_t id = next_id_++;
	out.queue.push_back({id, type, Bytes(data.begin(), data.end())});
	pump(to, out);
	return id;
}

// Take the next step towards delivering the front of the queue
void SecureChannel::pump(const UID& to, Outbound& out) {
	const auto now = Clock::now();
	if (out.queue.empty() || out.in_flight || now < out.retry_at) return;
	// never rekey halfway through a message: the peer may already have accepted it
	if (!out.key.empty() && out.sealed.empty() && now - out.established > rekeyAfter) out.key.clear();

	if (out.key.empty()) {
		if (out.kem) return; // HELLO already on its way
		out.kem = std::make_unique<crypto::KemKey>();
		out.session_id = crypto::random_bytes(16);
		out.welcome_deadline.reset();
		const Bytes signed_part = pack({to_bytes("hello"), me_.uid(), to, out.session_id, out.kem->public_key()});
		out.hello_msg = transmit(to, Msg::Hello,
		                         pack({out.session_id, out.kem->public_key(), me_.sign(signed_part)}));
		return;
	}

	if (out.sealed.empty()) { // first attempt under this key
		const auto& item = out.queue.front();
		Bytes plain{static_cast<std::uint8_t>(item.type >> 8), static_cast<std::uint8_t>(item.type)};
		plain.insert(plain.end(), item.data.begin(), item.data.end());
		const std::uint64_t counter = ++out.counter; // never used for two different messages
		const Bytes aad = pack({to_bytes("data"), out.session_id, me_.uid(), to});
		out.sealed = pack({out.session_id, counter_bytes(counter), crypto::seal(out.key, counter, aad, plain)});
	}
	out.in_flight = transmit(to, Msg::Data, out.sealed);
}

void SecureChannel::handle_hello(Delivery& d) {
	const Bytes* peer_pk = trust_.find(d.from());
	if (!peer_pk) return d.nack(); // not paired
	const auto f = unpack(d.data(), 3);
	if (!f) return d.discard();
	const auto& sid = (*f)[0];
	const auto& kem_pk = (*f)[1];
	const Bytes signed_part = pack({to_bytes("hello"), d.from(), me_.uid(), sid, kem_pk});
	if (!crypto::verify(*peer_pk, signed_part, (*f)[2])) return d.discard();

	Inbound& in = in_[d.from()];
	d.discard();
	if ((in.current && in.current->id == sid) || (in.pending && in.pending->id == sid)) return; // duplicate

	const auto enc = crypto::encapsulate(kem_pk);
	const Bytes welcome = pack({to_bytes("welcome"), d.from(), me_.uid(), sid, kem_pk, enc.ciphertext});
	// A replayed old HELLO only ever lands in `pending`, so it cannot knock out the working session
	in.pending = RxSession{sid, crypto::derive_key(enc.secret, crypto::sha256(welcome), "session"),
	                       crypto::derive_key(enc.secret, crypto::sha256(welcome), "ack")};
	transmit(d.from(), Msg::Welcome, pack({sid, enc.ciphertext, me_.sign(welcome)}));
}

void SecureChannel::handle_welcome(const UID& from, View body) {
	const Bytes* peer_pk = trust_.find(from);
	const auto it = out_.find(from);
	const auto f = unpack(body, 3);
	if (!peer_pk || it == out_.end() || !f) return;
	Outbound& out = it->second;
	if (!out.kem || (*f)[0] != out.session_id) return; // not the HELLO we are waiting on

	const Bytes welcome = pack({to_bytes("welcome"), me_.uid(), from, out.session_id, out.kem->public_key(), (*f)[1]});
	if (!crypto::verify(*peer_pk, welcome, (*f)[2])) return;
	const Secret secret = out.kem->decapsulate((*f)[1]);
	out.key = crypto::derive_key(secret, crypto::sha256(welcome), "session");
	out.ack_key = crypto::derive_key(secret, crypto::sha256(welcome), "ack");
	out.sealed.clear(); // anything sealed under the old key is useless now
	out.counter = 0;
	out.established = Clock::now();
	out.kem.reset(); // ephemeral private key is gone: forward secrecy
	pump(from, out);
}

void SecureChannel::handle_data(Delivery d) {
	const UID from = d.from();
	if (!is_paired(from)) return d.nack();
	const auto f = unpack(d.data(), 3);
	if (!f || (*f)[1].size() != 8) return d.discard();
	const auto& sid = (*f)[0];
	std::uint64_t counter = 0;
	for (std::uint8_t byte : (*f)[1]) counter = counter << 8 | byte;

	Inbound& in = in_[from];
	const bool is_pending = in.pending && in.pending->id == sid;
	const bool is_current = in.current && in.current->id == sid;
	if (!is_pending && !is_current) return d.discard(); // e.g. we restarted: sender makes a new session

	RxSession& s = is_pending ? *in.pending : *in.current;
	const auto plain = crypto::open(s.key, counter, pack({to_bytes("data"), sid, from, me_.uid()}), (*f)[2]);
	if (!plain || plain->size() < 2) return d.discard(); // forged
	Bytes proof = ack_proof(s.ack_key, sid, (*f)[1]);
	const std::uint64_t last = s.accepted->load();
	// Already accepted, but our proof got lost. discard() carries it back without touching
	// NetworkManager's duplicate filter, so a replayed copy cannot poison that filter.
	if (counter == last) return d.discard(std::move(proof));
	if (counter < last) return d.discard(); // old replay

	const auto accepted = s.accepted;
	if (is_pending) { // first proof that the peer holds the key
		in.current = std::move(in.pending);
		in.pending.reset();
	}
	if (!on_msg_) return d.throttle(); // no handler yet: ask the sender to try later

	const auto type = static_cast<std::uint16_t>((*plain)[0] << 8 | (*plain)[1]);
	const MessageId id = d.id();
	// Wrap the network Delivery in a plaintext one that forwards the app's answer to it
	auto outer = std::make_shared<Delivery>(std::move(d));
	on_msg_(Delivery(id, type, Bytes(plain->begin() + 2, plain->end()),
		[outer, accepted, counter, proof](Delivery::Result r, Bytes) {
			switch (r) {
			case Delivery::Result::ACCEPT_ACK: accepted->store(counter); outer->ack(proof); break;
			case Delivery::Result::REJECT_THROTTLE: outer->throttle(); break;
			case Delivery::Result::SILENT: outer->silent(); break;
			default: outer->nack(); break; // the network-level "discard" is reserved for stale keys
			}
		}));
}

void SecureChannel::handle_receipt(const Receipt& r) {
	const auto it = out_.find(r.to);
	if (it == out_.end()) return; // pairing / Welcome receipts: nothing to do
	Outbound& out = it->second;

	if (out.kem && r.id.sequence == out.hello_msg) {
		if (r.discarded) { // delivered
			out.welcome_deadline = Clock::now() + welcomeTimeout;
		} else { // refused (they don't consider us paired)
			out.kem.reset();
			out.retry_at = Clock::now() + retryDelay;
		}
		return;
	}
	if (!out.in_flight || r.id.sequence != *out.in_flight) return;
	out.in_flight.reset();

	// Only the proof counts as delivery. The plain ACK/NACK byte can be forged by anyone.
	const bool proven = crypto::mac_ok(out.ack_key,
		pack({out.session_id, counter_bytes(out.counter)}), r.extra_data);
	if (!proven && r.discarded) { // peer lost the session: encrypt again under new keys
		out.key.clear();
		out.sealed.clear();
		return pump(r.to, out);
	}
	if (!proven && r.accepted) { // forged or damaged ACK: send the identical bytes again later
		out.retry_at = Clock::now() + retryDelay;
		return;
	}
	out.sealed.clear();
	const std::uint64_t id = out.queue.front().id;
	out.queue.pop_front();
	pump(r.to, out);
	if (on_rcpt_) on_rcpt_({{me_.uid(), id}, r.to, proven, false, {}}); // last: the app may call unpair()
}

void SecureChannel::tick() {
	const auto now = Clock::now();
	if (pairing_ && now > pairing_->deadline) end_pairing(false, true);
	for (auto& [uid, out] : out_) {
		if (out.kem && out.welcome_deadline && now > *out.welcome_deadline) out.kem.reset();
		pump(uid, out);
	}
}
