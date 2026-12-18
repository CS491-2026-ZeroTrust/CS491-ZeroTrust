#ifndef NETWORK_MANAGER_HPP
#define NETWORK_MANAGER_HPP

#include <cstdint>
#include <array>
#include <functional>
#include <utility>
#include <span>
#include <optional>
#include <chrono>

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
} Receipt;

typedef struct Datagram {
	UID from;
	std::optional<MulticastId> to;
	std::uint16_t type;
	std::vector<std::uint8_t> data;
} Datagram;

// One received message
class Delivery {
public:
	enum class Result {
		ACCEPT_ACK,
		REJECT_NACK,
		REJECT_THROTTLE,
		SILENT
	};
	using ReplyFunc = std::function<void(Result)>;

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

	void ack() { answer(Result::ACCEPT_ACK); }
	void nack() { answer(Result::REJECT_NACK); }
	void throttle() { answer(Result::REJECT_THROTTLE); }
	void silent() { answer(Result::SILENT); }

private:
	void answer(Result r) {
		// make sure it's nullptr while even the first answer() runs
		if (ReplyFunc reply = std::exchange(reply_, nullptr)) reply(r);
	}

	MessageId id_;
	std::uint16_t type_;
	std::vector<std::uint8_t> data_;
	ReplyFunc reply_;
};

class NetworkManager {
public:
	static constexpr std::size_t kMaxMessage = 16 * 1024 * 1024;
	static constexpr std::size_t kMaxDatagram = 1200;

	explicit NetworkManager();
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

	// Run handlers, waits up to "wait" if there are none
	template <class Rep = std::chrono::milliseconds::rep, class Period = std::milli>
	void poll(std::chrono::duration<Rep, Period> wait = std::chrono::milliseconds{0});

private:

};

#endif
