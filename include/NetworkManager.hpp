#ifndef NETWORK_MANAGER_HPP
#define NETWORK_MANAGER_HPP

#include <cstdint>
#include <array>
#include <functional>
#include <utility>
#include <span>
#include <optional>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using UID = std::array<std::uint8_t, 32>;
using MulticastId = std::uint16_t;

typedef struct MessageId {
	UID sender;
	std::uint64_t sequence;
} MessageId;

// Outcome of a sent message
typedef struct Receipt {
	MessageId id;
	UID to;
	bool accepted;
	bool discarded;
	std::vector<std::uint8_t> extra_data;
} Receipt;

typedef struct Datagram {
	UID from;
	std::optional<MulticastId> to;
	std::uint16_t type;
	std::vector<std::uint8_t> data;
} Datagram;

// Device that answered discovered() or probed us, not authenticated
typedef struct Discovered {
	UID uid;
	std::string ipv4;
	std::uint16_t port;
	std::string name;
} Discovered;

// One received message
class Delivery {
public:
	enum class Result {
		ACCEPT_ACK, // send ACK, all is well
		REJECT_NACK, // send NACK, "I didn't catch that, retry"
		REJECT_THROTTLE, // "slow down, I'm busy"
		REJECT_DISCARD, // "don't send that again"
		SILENT
	};
	using ReplyFunc = std::function<void(Result, std::vector<std::uint8_t>)>;
	static constexpr std::size_t maxExtraData = 256;

	Delivery(MessageId id, std::uint16_t type, std::vector<std::uint8_t> data, ReplyFunc reply)
		: id_(id), type_(type), data_(std::move(data)), reply_(std::move(reply)) {}

	// only one instance can reply
	// all operators besides move are disabled
	Delivery(Delivery&& other)
		: id_(other.id_), type_(other.type_), data_(std::move(other.data_)), reply_(std::exchange(other.reply_, nullptr)) {}
	Delivery(const Delivery&) = delete;
	Delivery& operator=(const Delivery&) = delete;
    Delivery& operator=(Delivery&&) = delete;

	// destroying a delivery is the same as silencing it
	~Delivery() {
		silent();
	}

	MessageId id() const { return id_; }
	UID from() const { return id_.sender; }
	std::uint16_t type() const { return type_; }
	const std::vector<std::uint8_t>& data() const { return data_; }

	// Each answer may carry up to maxExtraData extra bytes. Up to application to interpret.
	using Data = std::vector<std::uint8_t>;

	void ack(Data extra = {}) { answer(Result::ACCEPT_ACK, std::move(extra)); }
	void nack(Data extra = {}) { answer(Result::REJECT_NACK, std::move(extra)); }
	void throttle(Data extra = {}) { answer(Result::REJECT_THROTTLE, std::move(extra)); }
	void discard(Data extra = {}) { answer(Result::REJECT_DISCARD, std::move(extra)); }
	void silent() { answer(Result::SILENT); }

private:
	void answer(Result r, std::vector<std::uint8_t> extra = {}) {
		if (extra.size() > maxExtraData) throw std::length_error("reply data too long");
		// make sure it's nullptr while even the first answer() runs
		if (ReplyFunc reply = std::exchange(reply_, nullptr)) reply(r, std::move(extra));
	}

	MessageId id_;
	std::uint16_t type_;
	std::vector<std::uint8_t> data_;
	ReplyFunc reply_;
};

class NetworkManager {
public:
	static constexpr std::size_t maxMessage = 16 * 1024 * 1024;
	static constexpr std::size_t maxDatagram = 1200;

	struct Config {
		UID self{}; // all zero = generate a random UID
		std::string name; // shown on discovery
		bool discoverable = true;
		std::string bind_address = "0.0.0.0"; // IPv4 only
		std::uint16_t port = 47800; // used for BOTH udp and tcp; 0 = pick any
		bool reuse_address = false; // SO_REUSEADDR on the udp socket
		std::uint16_t multicast_port = 0; // destination port for group sends; 0 = same as `port`

		std::string multicast_interface; // local IPv4 used for multicast, empty = OS default
		unsigned multicast_hops = 1; // multicast TTL
 
		std::chrono::milliseconds ping_interval{1000};
		std::chrono::milliseconds peer_timeout{3500}; // peer considered offline
		std::chrono::milliseconds connect_timeout{2000};
		std::chrono::milliseconds ack_timeout{5000}; // waiting for ACK/NACK/THROTTLE once the message is fully written
		std::chrono::milliseconds backoff_min{250}; // retry delay, doubles per consecutive failure
		std::chrono::milliseconds backoff_max{10000};
		std::size_t min_throughput = 64 * 1024; // bytes/s; extends the write timeout for big messages
		std::uint32_t max_nack_retries = 5; // retries after NACK before giving up (Receipt.accepted=false); 0 = forever
	};

	NetworkManager(); // default config
	explicit NetworkManager(const Config& config);
	~NetworkManager();

	// disable all operators
	NetworkManager(NetworkManager&&) = delete;
	NetworkManager(const NetworkManager&) = delete;
	NetworkManager& operator=(const NetworkManager&) = delete;
	NetworkManager& operator=(NetworkManager&&) = delete;

	// Save before returning, don't wait on network
	MessageId send(const UID& to, std::uint16_t type, std::span<const std::uint8_t> data);

	// Fire and forget, false = not sent
	bool send_datagram(const UID& to, std::uint16_t channel, std::span<const std::uint8_t> data);
	bool send_multicast(const MulticastId& to, std::uint16_t channel, std::span<const std::uint8_t> data);

	void on_message(std::function<void(Delivery)> handler);
	void on_receipt(std::function<void(const Receipt&)> handler);
	void on_datagram(std::function<void(const Datagram&)> handler);
	void on_discovered(std::function<void(const Discovered&)> handler);

	// Run handlers, waits up to "wait" if there are none
	template <class Rep = std::chrono::milliseconds::rep, class Period = std::milli>
	void poll(std::chrono::duration<Rep, Period> wait = std::chrono::milliseconds{0});

	// Broadcast a probe; replies arrive through on_discovered
	void discover(const std::string& broadcast_ipv4 = "255.255.255.255", std::uint16_t port = 0); // 0 is our port by default

	const UID& self() const;
	std::uint16_t port() const; 

	// The only way to create a peer
	// Map a UIDs to ip:port, counts as alive after its first packet.
	bool add_peer(const UID& uid, const std::string& ipv4, std::uint16_t port);
	bool peer_alive(const UID& uid) const;
 
	// Either a udp multicast IP
	bool set_multicast_group(MulticastId id, const std::string& group_ipv4);
	// or a list of target peers
	void set_multicast_members(MulticastId id, std::vector<UID> members);
	void remove_multicast(MulticastId id);

private:
	struct Impl;
	void poll_impl(std::chrono::nanoseconds wait);

	std::shared_ptr<Impl> impl_ptr;
};

template <class Rep, class Period>
void NetworkManager::poll(std::chrono::duration<Rep, Period> wait) {
	poll_impl(std::chrono::duration_cast<std::chrono::nanoseconds>(wait));
}

#endif
