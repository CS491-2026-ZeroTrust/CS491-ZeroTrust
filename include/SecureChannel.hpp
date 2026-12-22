// Single-threaded: call everything from one thread. All callbacks run inside poll().
// (Answering a Delivery is the exception: that is safe from any thread.)
#ifndef SECURE_CHANNEL_HPP
#define SECURE_CHANNEL_HPP

#include "Crypto.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <functional>

class SecureChannel {
public:
	static constexpr std::size_t maxPlaintext = NetworkManager::maxMessage - 256;

	// Takes over net's on_message, on_receipt and on_discovered handlers.
	// `net` and `identity` must outlive this object. Config::self must equal identity.uid().
	SecureChannel(NetworkManager& net, const crypto::Identity& identity, const std::string& trust_path);
	~SecureChannel();
	SecureChannel(const SecureChannel&) = delete; // no copying

	// pairing (once per peer, one at a time)
	bool start_pairing(const UID& peer);      // peer must have been discovered
	void confirm_pairing(bool codes_match);   // call after on_code, on BOTH devices
	void cancel_pairing();                    // give up at any stage; on_paired reports false
	bool is_paired(const UID& peer) const { return trust_.find(peer) != nullptr; }
	std::vector<UID> paired_peers() const { return trust_.peers(); }
	void unpair(const UID& peer);

	// messaging (paired peers only) 
	// Queued until it can be delivered. Returns an id for on_receipt, nullopt if not paired / too big.
	std::optional<std::uint64_t> send(const UID& to, std::uint16_t type, crypto::View data);

	// std::function = a function pointer that can also carry variables (see lambdas)
	void on_discovered(std::function<void(const Discovered&)> h) { on_found_ = std::move(h); }
	void on_code(std::function<void(const UID&, const std::string&)> h) { on_code_ = std::move(h); }
	void on_paired(std::function<void(const UID&, bool)> h) { on_paired_ = std::move(h); }
	void on_message(std::function<void(Delivery)> h) { on_msg_ = std::move(h); }
	void on_receipt(std::function<void(const Receipt&)> h) { on_rcpt_ = std::move(h); }

	void poll(std::chrono::milliseconds wait = std::chrono::milliseconds{0});

private:
	using Clock = std::chrono::steady_clock;

	// NetworkManager message types used by this layer. The app's type travels encrypted.
	enum class Msg : std::uint16_t {
		Commit = 1, Key, Reveal, Encaps, Finish, Accept, Abort, // pairing
		Hello, Welcome, Data                                    // sessions
	};

	struct Pairing {
		UID peer{};
		bool initiator = false;
		Msg expect{}; // the only message type we will take next
		crypto::Bytes id, peer_pk, nonce_i, nonce_r, kem_pk, commitment, ciphertext;
		std::unique_ptr<crypto::KemKey> kem; // initiator only
		crypto::Secret my_mac_key, peer_mac_key;
		bool code_shown = false, we_accept = false, they_accept = false;
		Clock::time_point deadline;
	};

	// Sessions are one-way: A->B and B->A each have their own, so two HELLOs can never collide.
	struct Outbound { // I send, peer receives
		struct Item { std::uint64_t id; std::uint16_t type; crypto::Bytes data; };
		std::deque<Item> queue;                  // plaintext, re-encrypted under new keys when needed
		std::optional<std::uint64_t> in_flight;  // network sequence number of queue.front()

		crypto::Bytes session_id;
		crypto::Secret key;                      // empty = no session
		crypto::Secret ack_key;                  // checks the peer's proof of acceptance
		crypto::Bytes sealed;                    // wire form of queue.front(), kept for identical resends
		std::uint64_t counter = 0;
		Clock::time_point established, retry_at;

		std::unique_ptr<crypto::KemKey> kem;     // set while a HELLO is outstanding
		std::uint64_t hello_msg = 0;
		std::optional<Clock::time_point> welcome_deadline;
	};
	struct RxSession {
		crypto::Bytes id;
		crypto::Secret key;
		crypto::Secret ack_key;
		// highest counter the app has ACKed; shared_ptr + atomic because a reply may outlive us / use another thread
		std::shared_ptr<std::atomic<std::uint64_t>> accepted = std::make_shared<std::atomic<std::uint64_t>>(0);
	};
	struct Inbound { // peer sends, I receive
		std::optional<RxSession> current;
		std::optional<RxSession> pending; // becomes current once a message proves the peer has the key
	};

	void handle(Delivery d);
	void handle_pairing(Msg kind, const UID& from, crypto::View body);
	void handle_hello(Delivery& d);
	void handle_welcome(const UID& from, crypto::View body);
	void handle_data(Delivery d);
	void handle_receipt(const Receipt& r);

	std::uint64_t transmit(const UID& to, Msg kind, crypto::View body);
	crypto::Bytes transcript() const;
	void show_code();
	void finish_if_both_accepted();
	void end_pairing(bool ok, bool tell_peer);
	void pump(const UID& to, Outbound& out);
	void tick();

	NetworkManager& net_;
	const crypto::Identity& me_;
	crypto::TrustStore trust_;

	std::map<UID, Discovered> seen_;
	std::optional<Pairing> pairing_;
	std::map<UID, Outbound> out_;
	std::map<UID, Inbound> in_;
	std::uint64_t next_id_ = 1;

	std::function<void(const Discovered&)> on_found_;
	std::function<void(const UID&, const std::string&)> on_code_;
	std::function<void(const UID&, bool)> on_paired_;
	std::function<void(Delivery)> on_msg_;
	std::function<void(const Receipt&)> on_rcpt_;
};

#endif
