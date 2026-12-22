#ifndef ASIO_STANDALONE
#define ASIO_STANDALONE
#endif

#include "NetworkManager.hpp"
#include <asio.hpp>

#include <system_error>
#include <optional>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <future>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <variant>

namespace {

using Clock = std::chrono::steady_clock;

struct UidHash {
	std::size_t operator()(const UID& u) const noexcept {
		std::size_t h; // UIDs are hashes, but hash tables expect a standard type to compare
		std::memcpy(&h, u.data(), sizeof h);
		return h;
	}
};


// wire format
// UDP packet: 
//     38-byte header: 'N' 'E' 'T' 'M' (4) | version (1) | kind (1) | from (32)
//     body types:
//         PING/PONG: 		nonce (64)
//         DATAGRAM: 		to (32) | channel (2) | payload
//         MCAST_GROUP: 	mid (2) | channel (2) | payload
//         MCAST_FANOUT: 	to (32) | mid (2) | channel (2) | payload
//         DISCOVER/HERE:	name
//
// TCP packet:
//     40-byte header: len (32) | kind (1)
//     body types:
//         MSG:		to (32) | from (32) | seq (8) | type (2) | payload
//         RESP:	seq (8) | result (1)
//
// Integers big endian by default

constexpr std::array<std::uint8_t, 4> magic = {'N','E','T','M'};
constexpr std::uint8_t wireVersion = 1;

enum PacketKind : std::uint8_t {
	udp_ping = 1,
	udp_pong = 2,
	udp_datagram = 3,
	udp_mcast_group = 4,
	udp_mcast_fanout = 5,
	udp_discover = 6,
	udp_here = 7
};

enum FrameKind : std::uint8_t {
	tcp_msg = 1,
	tcp_resp = 2
};

constexpr std::size_t maxName = 64;
constexpr std::size_t maxFrame = NetworkManager::maxMessage + 256;

// Writes integers big-endian
class Writer {
public:
	explicit Writer(std::vector<std::uint8_t>& out) : b(out) {}
	Writer& u8(std::uint8_t v) { b.push_back(v); return *this; }
	Writer& u16(std::uint16_t v) { return u8(static_cast<std::uint8_t>(v >> 8)).u8(static_cast<std::uint8_t>(v)); }
	Writer& u32(std::uint32_t v) { return u16(static_cast<std::uint16_t>(v >> 16)).u16(static_cast<std::uint16_t>(v)); }
	Writer& u64(std::uint64_t v) { return u32(static_cast<std::uint32_t>(v >> 32)).u32(static_cast<std::uint32_t>(v)); }
	Writer& uid(const UID& u) { b.insert(b.end(), u.begin(), u.end()); return *this; }
	Writer& bytes(std::span<const std::uint8_t> d) { b.insert(b.end(), d.begin(), d.end()); return *this; }

private:
	std::vector<std::uint8_t>& b;
};

// Reads integers big-endian
class Reader {
public:
	explicit Reader(std::span<const std::uint8_t> byte_span) : s(byte_span) {}
	std::uint8_t u8() { return take(1) ? s[pos - 1] : 0; }
	std::uint16_t u16() { auto hi = u8(); return static_cast<std::uint16_t>(hi << 8 | u8()); }
	std::uint32_t u32() { std::uint32_t hi = u16(); return hi << 16 | u16(); }
	std::uint64_t u64() { std::uint64_t hi = u32(); return hi << 32 | u32(); }
	UID uid() {
		UID u{};
		if (take(u.size())) std::memcpy(u.data(), s.data() + pos - u.size(), u.size());
		return u;
	}
	std::span<const std::uint8_t> rest() { auto r = s.subspan(pos); pos = s.size(); return r; }
	bool ok() const { return okVar; }

private:
	bool take(std::size_t n) {
		if (!okVar || s.size() - pos < n) { okVar = false; return false; }
		pos += n;
		return true;
	}
	std::span<const std::uint8_t> s;
	std::size_t pos = 0;
	bool okVar = true;
};

Writer begin_packet(std::vector<std::uint8_t>& buf, PacketKind kind, const UID& from) {
	Writer w(buf);
	for (const uint8_t c : magic) {
		w.u8(c);
	}
	w.u8(wireVersion).u8(kind).uid(from);
	return w;
}

std::vector<std::uint8_t> make_resp_frame(std::uint64_t seq, Delivery::Result r, std::span<const std::uint8_t> extra) {
	std::vector<std::uint8_t> f;
	Writer(f).u32(static_cast<std::uint32_t>(1 + 8 + 1 + extra.size())).u8(tcp_resp).u64(seq).u8(static_cast<std::uint8_t>(r)).bytes(extra);
	return f;
}

std::vector<std::uint8_t> make_msg_frame(const UID& to, const UID& from, std::uint64_t seq,
                                         std::uint16_t type, std::span<const std::uint8_t> data) {
	const std::size_t body = 1 + 32 + 32 + 8 + 2 + data.size();
	std::vector<std::uint8_t> f;
	f.reserve(4 + body);
	Writer(f).u32(static_cast<std::uint32_t>(body)).u8(tcp_msg).uid(to).uid(from).u64(seq).u16(type).bytes(data);
	return f;
}

std::uint64_t now_micros() {
	return static_cast<std::uint64_t>(
		std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

asio::awaitable<void> sleep_for(Clock::duration d) {
	asio::steady_timer t(co_await asio::this_coro::executor, d);
	co_await t.async_wait(asio::as_tuple(asio::use_awaitable));
}

asio::awaitable<std::error_code> await_with_timeout(asio::awaitable<std::error_code> op, Clock::duration d) {
	auto ex = co_await asio::this_coro::executor;

	auto [ep, value] = co_await asio::co_spawn(
			ex, 
			std::move(op), 
			asio::cancel_after(d, asio::as_tuple(asio::use_awaitable))); // pack exception into a tuple

	// rethrow exception to inspect it
	if (ep) {
		try { std::rethrow_exception(ep); }
		catch (const std::system_error& e) {
			if (e.code() == asio::error::operation_aborted)
				co_return asio::error::make_error_code(asio::error::timed_out);
			throw;
		}
	}

	co_return std::move(value);
}

asio::awaitable<std::error_code> connect_to(asio::ip::tcp::socket& s, asio::ip::tcp::endpoint ep) {
	auto [error] = co_await s.async_connect(ep, asio::as_tuple(asio::use_awaitable));
	co_return error;
}

asio::awaitable<std::error_code> write_all(asio::ip::tcp::socket& s, const std::vector<std::uint8_t>& buf) {
	auto [error, n] = co_await asio::async_write(s, asio::buffer(buf), asio::as_tuple(asio::use_awaitable));
	co_return error;
}

asio::awaitable<std::error_code> read_frame(asio::ip::tcp::socket& s, std::vector<std::uint8_t>& body, std::size_t max_body) {
	std::array<std::uint8_t, 4> length_header;
	auto [error, n] = co_await asio::async_read(s, asio::buffer(length_header), asio::as_tuple(asio::use_awaitable));
	if (error)
		co_return error;

	const std::size_t len = Reader(length_header).u32();
	if (len == 0 || len > max_body)
		co_return asio::error::make_error_code(asio::error::message_size);

	body.resize(len);
	auto [error2, n2] = co_await asio::async_read(s, asio::buffer(body), asio::as_tuple(asio::use_awaitable));

	co_return error2;
}

// inter-coroutine signal
// sleep coroutine until signal arrives, or return immediately if it already arrived
class Signal {
public:
	explicit Signal(asio::io_context& io) : timer(io) {}

	asio::awaitable<void> wait() {
		if (!notified) {
			timer.expires_at(Clock::time_point::max());
			waiting = true;
			co_await timer.async_wait(asio::as_tuple(asio::use_awaitable));
			waiting = false;
		}
		notified = false;
	}
	void notify() {
		notified = true;
		if (waiting) timer.cancel();
	}

private:
	asio::steady_timer timer;
	bool notified = false, waiting = false;
};

struct Outgoing {
	std::uint64_t seq;
	std::vector<std::uint8_t> frame;
};

struct Peer {
	Peer(asio::io_context& io, const UID& u) : uid(u), wake(io) {}
	UID uid;

	bool known = false;
	std::optional<asio::ip::udp::endpoint> ep;
	bool alive = false;
	Clock::time_point last_seen{};

	std::deque<Outgoing> queue;
	Signal wake;
	bool sender_started = false;
};

// CRTP, 
struct Session : std::enable_shared_from_this<Session> {
	explicit Session(asio::ip::tcp::socket s) : sock(std::move(s)) {}

	asio::ip::tcp::socket sock;
	std::deque<std::vector<std::uint8_t>> out;
	bool writing = false;
	void send(std::vector<std::uint8_t> frame);
};

asio::awaitable<void> session_write_loop(std::shared_ptr<Session> s) {
	while (!s->out.empty()) {
		auto frame = std::move(s->out.front());
		s->out.pop_front();
		auto [ec, n] = co_await asio::async_write(s->sock, asio::buffer(frame), asio::as_tuple(asio::use_awaitable));
		if (ec) { s->out.clear(); break; }
	}
	s->writing = false;
}

void Session::send(std::vector<std::uint8_t> frame) {
	out.push_back(std::move(frame));
	if (!writing) {
		writing = true;
		asio::co_spawn(sock.get_executor(), session_write_loop(shared_from_this()), asio::detached);
	}
}

} // namespace

// CRTP
struct NetworkManager::Impl : std::enable_shared_from_this<Impl> {
	using Event = std::variant<Delivery, Receipt, Datagram, Discovered>;

	// receiver-side de-duplication for one remote sender
	struct Inbound {
		bool has_acked = false;
		std::uint64_t last_acked = 0;
		std::vector<std::uint8_t> last_extra; // data sent with last ACK
		std::set<std::uint64_t> pending;  // delivered to the app, not answered yet
	};
	struct Mcast {
		std::optional<asio::ip::address_v4> group;
		std::vector<UID> members;
	};

	Config cfg;
	UID self;
	std::atomic<std::uint64_t> next_seq;
	std::atomic<bool> stopping{false};

	asio::io_context io{1};
	asio::ip::udp::socket udp_sock;
	asio::ip::tcp::acceptor acceptor;
	std::thread thread;

	mutable std::mutex mu;  // guards: peers (and the endpoint/alive/last_seen fields of each Peer), mcast
	std::unordered_map<UID, std::shared_ptr<Peer>, UidHash> peers;
	std::unordered_map<MulticastId, Mcast> mcast;

	std::map<asio::ip::address_v4, int> group_refs;
	std::unordered_map<UID, Inbound, UidHash> inbound;

	std::mutex ev_mu;  // guards: events and the three handlers
	std::condition_variable ev_cv;
	std::deque<Event> events;
	std::function<void(Delivery)> on_msg;
	std::function<void(const Receipt&)> on_rcpt;
	std::function<void(const Datagram&)> on_dgram;
	std::function<void(const Discovered&)> on_found;


	explicit Impl(const Config& c)
		: cfg(c), self(c.self), next_seq(now_micros()), udp_sock(io), acceptor(io) {
		// Sequence numbers start at the wall clock to avoid reuse on restart
		if (self == UID{}) throw std::runtime_error("Host does not have a UID hash.");
		cfg.min_throughput = std::max<std::size_t>(cfg.min_throughput, 1);

		const auto bind_addr = asio::ip::make_address_v4(cfg.bind_address);  // throws on garbage
		udp_sock.open(asio::ip::udp::v4());
		udp_sock.set_option(asio::socket_base::reuse_address(cfg.reuse_address));
		udp_sock.set_option(asio::socket_base::broadcast(true));
		udp_sock.bind(asio::ip::udp::endpoint(bind_addr, cfg.port));
		cfg.port = udp_sock.local_endpoint().port();

		udp_sock.set_option(asio::ip::multicast::hops(cfg.multicast_hops));
		if (!cfg.multicast_interface.empty())
			udp_sock.set_option(asio::ip::multicast::outbound_interface(asio::ip::make_address_v4(cfg.multicast_interface)));

		acceptor.open(asio::ip::tcp::v4());
		acceptor.set_option(asio::socket_base::reuse_address(true));
		acceptor.bind(asio::ip::tcp::endpoint(bind_addr, cfg.port));
		acceptor.listen();
	}

	void start() {
		asio::co_spawn(io, udp_receive_loop(), asio::detached);
		asio::co_spawn(io, accept_loop(), asio::detached);
		asio::co_spawn(io, heartbeat_loop(), asio::detached);
		thread = std::thread([this] { io.run(); });
	}

	void stop() {
		stopping = true;
		io.stop();
		if (thread.joinable()) thread.join();
		ev_cv.notify_all();
	}

	// Run f on the IO thread and wait for its result.
	template <class F>
	auto run_on_io(F f) {
		using R = decltype(f());
		std::packaged_task<R()> task(std::move(f));
		auto fut = task.get_future();
		asio::post(io, [t = std::move(task)]() mutable { t(); });
		return fut.get();
	}

	template <class T>
	void push_event(T&& v) {
		{
			std::lock_guard lk(ev_mu);
			events.emplace_back(std::in_place_type<std::remove_cvref_t<T>>, std::forward<T>(v));
		}
		ev_cv.notify_one();
	}


	std::shared_ptr<Peer> get_or_create_peer(const UID& uid) {
		std::lock_guard lk(mu);
		auto& slot = peers[uid];
		if (!slot) slot = std::make_shared<Peer>(io, uid);
		return slot;
	}

	std::optional<asio::ip::udp::endpoint> endpoint_of(const UID& uid) const {
		std::lock_guard lk(mu);
		auto it = peers.find(uid);
		return it == peers.end() ? std::nullopt : it->second->ep;
	}

	// Called for every sign of life from a UID. Only known UIDs are tracked.
	// `ep` is only known for udp traffic.
	void mark_seen(const UID& uid, const std::optional<asio::ip::udp::endpoint>& ep) {
		std::shared_ptr<Peer> p;
		bool revived = false;
		{
			std::lock_guard lk(mu);
			auto it = peers.find(uid);
			if (it == peers.end() || !it->second->known) return;  // unknown peer, ignored
			p = it->second;
			if (ep) p->ep = *ep;
			p->last_seen = Clock::now();
			if (!p->alive) { p->alive = true; revived = true; }
		}
		if (revived) p->wake.notify();  // peer re-appeared
	}



	bool send_packet(const asio::ip::udp::endpoint& to, const std::vector<std::uint8_t>& pkt) {
		std::error_code ec;
		udp_sock.send_to(asio::buffer(pkt), to, 0, ec);  // fire and forget
		return !ec;
	}

	void post_packet(const asio::ip::udp::endpoint& to, std::vector<std::uint8_t> pkt) {
		asio::post(io, [this, to, p = std::move(pkt)] { send_packet(to, p); });
	}

	void send_ping(const asio::ip::udp::endpoint& to) {
		std::vector<std::uint8_t> b;
		begin_packet(b, udp_ping, self).u64(static_cast<std::uint64_t>(Clock::now().time_since_epoch().count()));
		send_packet(to, b);
	}

	std::vector<std::uint8_t> discovery_packet(PacketKind kind) const {
		std::vector<std::uint8_t> b;
		const auto* name = reinterpret_cast<const std::uint8_t*>(cfg.name.data());
		begin_packet(b, kind, self).bytes({name, std::min(cfg.name.size(), maxName)});
		return b;
	}

	asio::awaitable<void> heartbeat_loop() {
		asio::steady_timer timer(io);
		while (!stopping) {
			std::vector<asio::ip::udp::endpoint> targets;
			{
				std::lock_guard lk(mu);
				const auto now = Clock::now();
				for (auto& [uid, p] : peers) {
					if (p->alive && now - p->last_seen > cfg.peer_timeout) p->alive = false;
					if (p->ep) targets.push_back(*p->ep);  // dead peers are pinged too: that is how we notice them coming back
				}
			}
			for (auto& ep : targets) send_ping(ep);

			timer.expires_after(cfg.ping_interval);
			auto [ec] = co_await timer.async_wait(asio::as_tuple(asio::use_awaitable));
			if (ec) co_return;
		}
	}

	asio::awaitable<void> udp_receive_loop() {
		std::array<std::uint8_t, 2048> buf;
		asio::ip::udp::endpoint src;
		for (;;) {
			auto [ec, n] = co_await udp_sock.async_receive_from(asio::buffer(buf), src, asio::as_tuple(asio::use_awaitable));
			if (ec) {
				if (stopping || ec == asio::error::operation_aborted || ec == asio::error::bad_descriptor) co_return;
				if (ec != asio::error::message_size) co_await sleep_for(std::chrono::milliseconds(10));
				continue;
			}
			handle_packet(std::span<const std::uint8_t>(buf.data(), n), src);
		}
	}

	bool group_joined(MulticastId id) const {
		std::lock_guard lk(mu);
		auto it = mcast.find(id);
		return it != mcast.end() && it->second.group;
	}

	void handle_packet(std::span<const std::uint8_t> pkt, const asio::ip::udp::endpoint& src) {
		Reader r(pkt);
		if (r.u8() != magic[0] || r.u8() != magic[1] || r.u8() != magic[2] || r.u8() != magic[3] || r.u8() != wireVersion) return;
		const auto kind = r.u8();
		const UID from = r.uid();
		if (!r.ok() || from == self) return;  // garbage, or our own multicast echoing back

		mark_seen(from, src);

		switch (kind) {
		case udp_ping: {
			const auto nonce = r.u64();
			if (!r.ok()) return;
			std::vector<std::uint8_t> b;
			begin_packet(b, udp_pong, self).u64(nonce);
			send_packet(src, b);
			break;
		}
		case udp_pong:
			break;  // mark_seen already did the work
		case udp_datagram: {
			const UID to = r.uid();
			const auto channel = r.u16();
			if (!r.ok() || to != self) return;
			auto d = r.rest();
			push_event(Datagram{from, std::nullopt, channel, std::vector<std::uint8_t>(d.begin(), d.end())});
			break;
		}
		case udp_mcast_group: {
			const auto mid = r.u16();
			const auto channel = r.u16();
			if (!r.ok() || !group_joined(mid)) return;  // group traffic is only for ids we mapped ourselves
			auto d = r.rest();
			push_event(Datagram{from, mid, channel, std::vector<std::uint8_t>(d.begin(), d.end())});
			break;
		}
		case udp_mcast_fanout: {
			const UID to = r.uid();
			const auto mid = r.u16();
			const auto channel = r.u16();
			if (!r.ok() || to != self) return;
			auto d = r.rest();
			push_event(Datagram{from, mid, channel, std::vector<std::uint8_t>(d.begin(), d.end())});
			break;
		}
		case udp_discover:
			if (kind == udp_discover) {
				if (!cfg.discoverable) return;
				send_packet(src, discovery_packet(udp_here));
			}
			// mind the fall-through here!
		case udp_here: {
			auto name = r.rest();
			name = name.first(std::min(name.size(), maxName));
			push_event(Discovered{from, src.address().to_string(), src.port(), std::string(name.begin(), name.end())});
			break;
		}
		default:
			break;
		}
	}

	void drop_mapping(MulticastId id) {
		std::optional<asio::ip::address_v4> old;
		{
			std::lock_guard lk(mu);
			auto it = mcast.find(id);
			if (it == mcast.end()) return;
			old = it->second.group;
			mcast.erase(it);
		}
		if (old && --group_refs[*old] <= 0) {
			group_refs.erase(*old);
			std::error_code ec;
			udp_sock.set_option(asio::ip::multicast::leave_group(*old, interface_addr()), ec);
		}
	}

	asio::ip::address_v4 interface_addr() const {
		return cfg.multicast_interface.empty() ? asio::ip::address_v4::any() : asio::ip::make_address_v4(cfg.multicast_interface);
	}

	bool map_group(MulticastId id, asio::ip::address_v4 group) {
		drop_mapping(id);
		if (group_refs[group] == 0) {
			std::error_code ec;
			udp_sock.set_option(asio::ip::multicast::join_group(group, interface_addr()), ec);
			if (ec) { group_refs.erase(group); return false; }
		}
		++group_refs[group];
		std::lock_guard lk(mu);
		mcast[id].group = group;
		return true;
	}

	void map_members(MulticastId id, std::vector<UID> members) {
		drop_mapping(id);
		std::lock_guard lk(mu);
		mcast[id].members = std::move(members);
	}



	void enqueue(const UID& to, Outgoing o) {
		auto p = get_or_create_peer(to);
		p->queue.push_back(std::move(o));
		if (!p->sender_started) {
			p->sender_started = true;
			asio::co_spawn(io, run_sender(p), asio::detached);
		} else {
			p->wake.notify();
		}
	}

	std::chrono::milliseconds backoff(std::uint32_t attempt) const {
		const auto shift = std::min<std::uint32_t>(attempt ? attempt - 1 : 0, 16);
		return std::min(cfg.backoff_max, std::chrono::milliseconds(cfg.backoff_min * (1LL << shift)));
	}

	std::pair<bool, std::optional<asio::ip::udp::endpoint>> snapshot(const Peer& p) const {
		std::lock_guard lk(mu);
		return {p.alive, p.ep};
	}

	void finish(Peer& p, bool accepted, bool discarded, std::vector<std::uint8_t> extra) {
		Receipt r{MessageId{self, p.queue.front().seq}, p.uid, accepted, discarded, std::move(extra)};
		p.queue.pop_front();
		push_event(std::move(r));
	}

	// Stop-and-wait: send the head of the queue, wait for the verdict, repeat.
	//  ACK        -> done, next message
	//  NACK       -> retry with backoff (after max_nack_retries: give up, Receipt{accepted=false})
	//  THROTTLE   -> retry with a gentler backoff, never gives up
	//  timeout/io -> retry with backoff, never gives up
	//  peer dead  -> sleep until the heartbeat sees it again
	asio::awaitable<void> run_sender(std::shared_ptr<Peer> p) {
		auto ex = co_await asio::this_coro::executor;
		asio::ip::tcp::socket sock(ex);
		std::uint32_t failures = 0, nacks = 0, throttles = 0;
		auto close_sock = [&] { std::error_code ig; sock.close(ig); };

		while (!stopping) {
			bool alive;
			std::optional<asio::ip::udp::endpoint> ep;
			std::tie(alive, ep) = snapshot(*p);

			if (p->queue.empty() || !alive || !ep) {
				close_sock();  // idle or unreachable: next burst starts with a fresh connection
				co_await p->wake.wait();
				continue;
			}

			Outgoing& msg = p->queue.front();
			std::error_code ec;

			if (!sock.is_open()) {
				sock = asio::ip::tcp::socket(ex);
				ec = co_await await_with_timeout(connect_to(sock, asio::ip::tcp::endpoint(ep->address(), ep->port())), cfg.connect_timeout);
				if (!ec) {
					std::error_code ig;
					sock.set_option(asio::ip::tcp::no_delay(true), ig);
					sock.set_option(asio::socket_base::keep_alive(true), ig);
				}
			}

			std::uint8_t verdict = 0;
			std::vector<std::uint8_t> extra;
			if (!ec) {
				const auto budget = cfg.ack_timeout + std::chrono::milliseconds(msg.frame.size() * 1000 / cfg.min_throughput);
				ec = co_await await_with_timeout(write_all(sock, msg.frame), budget);
			}
			if (!ec) {
				std::vector<std::uint8_t> body;
				ec = co_await await_with_timeout(read_frame(sock, body, 1 + 8 + 1 + Delivery::maxExtraData), cfg.ack_timeout);
				if (!ec) {
					Reader r(body);
					const auto kind = r.u8();
					const auto seq = r.u64();
					verdict = r.u8();
					const auto rest = r.rest();
					extra.assign(rest.begin(), rest.end());
					if (!r.ok() || kind != tcp_resp || seq != msg.seq || verdict > static_cast<std::uint8_t>(Delivery::Result::REJECT_DISCARD))
						ec = asio::error::make_error_code(asio::error::invalid_argument);
				}
			}

			if (ec) {
				// A half-finished exchange leaves the stream in an unknown state: always start over.
				close_sock();
				co_await sleep_for(backoff(++failures));
				continue;
			}
			failures = 0;

			switch (static_cast<Delivery::Result>(verdict)) {
			case Delivery::Result::ACCEPT_ACK:
				finish(*p, true, false, std::move(extra));
				nacks = throttles = 0;
				break;
			case Delivery::Result::REJECT_NACK:
				if (cfg.max_nack_retries && ++nacks > cfg.max_nack_retries) {
					finish(*p, false, false, std::move(extra));
					nacks = throttles = 0;
				} else {
					co_await sleep_for(backoff(nacks));
				}
				break;
			case Delivery::Result::REJECT_DISCARD:
				finish(*p, false, true, std::move(extra));
				nacks = throttles = 0;
				break;
			default:  // REJECT_THROTTLE
				co_await sleep_for(backoff(++throttles + 2));
				break;
			}
		}
	}


	asio::awaitable<void> accept_loop() {
		for (;;) {
			auto [ec, sock] = co_await acceptor.async_accept(asio::as_tuple(asio::use_awaitable));
			if (ec) {
				if (stopping || ec == asio::error::operation_aborted || ec == asio::error::bad_descriptor) co_return;
				co_await sleep_for(std::chrono::milliseconds(100));  // e.g. out of file descriptors: don't spin
				continue;
			}
			std::error_code ig;
			sock.set_option(asio::ip::tcp::no_delay(true), ig);
			sock.set_option(asio::socket_base::keep_alive(true), ig);
			asio::co_spawn(io, run_session(std::make_shared<Session>(std::move(sock))), asio::detached);
		}
	}

	asio::awaitable<void> run_session(std::shared_ptr<Session> s) {
		std::vector<std::uint8_t> body;
		for (;;) {
			if (co_await read_frame(s->sock, body, maxFrame)) break;
			if (!handle_frame(s, body)) break;  // protocol violation: drop the connection
		}
		std::error_code ig;
		s->sock.close(ig);
	}

	bool handle_frame(const std::shared_ptr<Session>& s, const std::vector<std::uint8_t>& body) {
		Reader r(body);
		if (r.u8() != tcp_msg) return false;
		const UID to = r.uid();
		const UID from = r.uid();
		const auto seq = r.u64();
		const auto type = r.u16();
		if (!r.ok() || to != self) return false;  // wrong recipient (stale address?) or garbage
		auto payload = r.rest();

		mark_seen(from, std::nullopt);

		Inbound& in = inbound[from];
		if (in.has_acked && seq <= in.last_acked) {
			// Our ACK got lost and the sender retried. Re-ACK, don't deliver twice.
			std::span<const std::uint8_t> extra;
			if (seq == in.last_acked) extra = in.last_extra;
			s->send(make_resp_frame(seq, Delivery::Result::ACCEPT_ACK, extra));
			return true;
		}
		if (!in.pending.insert(seq).second) return true;  // retry of something the app is still looking at

		const MessageId id{from, seq};
		std::weak_ptr<Impl> weak_self = weak_from_this();
		std::weak_ptr<Session> weak_session = s;
		// Delivery may be answered from anywhere
		Delivery d(id, type, std::vector<std::uint8_t>(payload.begin(), payload.end()),
			[weak_self, weak_session, id](Delivery::Result res, std::vector<std::uint8_t> extra) {
				auto impl = weak_self.lock();
				if (!impl) return;
				asio::post(impl->io, [weak_self, weak_session, id, res, extra = std::move(extra)] {
					if (auto im = weak_self.lock()) im->handle_reply(weak_session, id, res, extra);
				});
			});
		push_event(std::move(d));
		return true;
	}

	void handle_reply(const std::weak_ptr<Session>& ws, const MessageId& id, Delivery::Result res, const std::vector<std::uint8_t>& extra) {
		Inbound& in = inbound[id.sender];
		in.pending.erase(id.sequence);
		if (res == Delivery::Result::SILENT) return;
		if (res == Delivery::Result::ACCEPT_ACK) {
			if (!in.has_acked || id.sequence >= in.last_acked) {
				in.last_acked = id.sequence;
				in.last_extra = extra;
			}
			in.has_acked = true;
		}
		if (auto s = ws.lock()) s->send(make_resp_frame(id.sequence, res, extra));
		// if the connection is gone the sender retries; for ACKs the retry is answered from last_acked
	}	
	
};




NetworkManager::NetworkManager() : NetworkManager(Config{}) {}

NetworkManager::NetworkManager(const Config& config) : impl_ptr(std::make_shared<Impl>(config)) {
	impl_ptr->start();
}

NetworkManager::~NetworkManager() {
	if (impl_ptr) impl_ptr->stop();
	impl_ptr.reset();  // queued Deliveries die here; their replies find the Impl gone and do nothing
}

const UID& NetworkManager::self() const { return impl_ptr->self; }
std::uint16_t NetworkManager::port() const { return impl_ptr->cfg.port; }

MessageId NetworkManager::send(const UID& to, std::uint16_t type, std::span<const std::uint8_t> data) {
	if (data.size() > maxMessage) throw std::length_error("NetworkManager::send: message too large");
	Impl& s = *impl_ptr;
	if (to == s.self) throw std::invalid_argument("NetworkManager::send: cannot send to self");

	const std::uint64_t seq = s.next_seq.fetch_add(1);
	// The payload is copied into the queue entry here, on the caller's thread: once we return the message is ours
	Outgoing out{seq, make_msg_frame(to, s.self, seq, type, data)};
	asio::post(s.io, [&s, to, o = std::move(out)]() mutable { s.enqueue(to, std::move(o)); });
	return MessageId{s.self, seq};
}

bool NetworkManager::send_datagram(const UID& to, std::uint16_t channel, std::span<const std::uint8_t> data) {
	Impl& s = *impl_ptr;
	if (data.size() > maxDatagram || s.stopping) return false;
	auto ep = s.endpoint_of(to);
	if (!ep) return false;
	std::vector<std::uint8_t> pkt;
	begin_packet(pkt, udp_datagram, s.self).uid(to).u16(channel).bytes(data);
	s.post_packet(*ep, std::move(pkt));
	return true;
}

bool NetworkManager::send_multicast(const MulticastId& to, std::uint16_t channel, std::span<const std::uint8_t> data) {
	Impl& s = *impl_ptr;
	if (data.size() > maxDatagram || s.stopping) return false;

	std::optional<asio::ip::address_v4> group;
	std::vector<std::pair<UID, asio::ip::udp::endpoint>> targets;
	{
		std::lock_guard lk(s.mu);
		auto it = s.mcast.find(to);
		if (it == s.mcast.end()) return false;
		group = it->second.group;
		if (!group) {
			for (const UID& uid : it->second.members) {
				auto pi = s.peers.find(uid);
				if (pi != s.peers.end() && pi->second->ep) targets.emplace_back(uid, *pi->second->ep);
			}
		}
	}

	if (group) {
		std::vector<std::uint8_t> pkt;
		begin_packet(pkt, udp_mcast_group, s.self).u16(to).u16(channel).bytes(data);
		s.post_packet(asio::ip::udp::endpoint(*group, s.cfg.multicast_port ? s.cfg.multicast_port : s.cfg.port), std::move(pkt));
		return true;
	}
	for (auto& [uid, ep] : targets) {
		std::vector<std::uint8_t> pkt;
		begin_packet(pkt, udp_mcast_fanout, s.self).uid(uid).u16(to).u16(channel).bytes(data);
		s.post_packet(ep, std::move(pkt));
	}
	return !targets.empty();
}

void NetworkManager::on_message(std::function<void(Delivery)> h) {
	std::lock_guard lk(impl_ptr->ev_mu);
	impl_ptr->on_msg = std::move(h);
}
void NetworkManager::on_receipt(std::function<void(const Receipt&)> h) {
	std::lock_guard lk(impl_ptr->ev_mu);
	impl_ptr->on_rcpt = std::move(h);
}
void NetworkManager::on_datagram(std::function<void(const Datagram&)> h) {
	std::lock_guard lk(impl_ptr->ev_mu);
	impl_ptr->on_dgram = std::move(h);
}

void NetworkManager::on_discovered(std::function<void(const Discovered&)> h) {
	std::lock_guard lk(impl_ptr->ev_mu);
	impl_ptr->on_found = std::move(h);
}

void NetworkManager::discover(const std::string& broadcast_ipv4, std::uint16_t port) {
	Impl& s = *impl_ptr;
	std::error_code ec;
	const auto addr = asio::ip::make_address_v4(broadcast_ipv4, ec);
	if (ec) return;
	s.post_packet({addr, port ? port : s.cfg.port}, s.discovery_packet(udp_discover));
}

void NetworkManager::poll_impl(std::chrono::nanoseconds wait) {
	Impl& s = *impl_ptr;
	std::unique_lock lk(s.ev_mu);
	if (s.events.empty() && wait > std::chrono::nanoseconds::zero())
		s.ev_cv.wait_for(lk, wait, [&] { return !s.events.empty() || s.stopping.load(); });

	// Messages that arrive while no on_message handler is bound are kept (unanswered, so the sender
	// keeps retrying) and are offered again on the next poll. Receipts/datagrams without a handler are dropped.
	std::deque<Impl::Event> retained;
	auto restore = [&] {
		if (!lk.owns_lock()) lk.lock();
		while (!retained.empty()) {
			s.events.push_front(std::move(retained.back()));
			retained.pop_back();
		}
	};

	try {
		// Only handle what is queued right now; anything produced while handlers run waits for the next poll.
		for (std::size_t n = s.events.size(); n-- > 0 && !s.events.empty();) {
			Impl::Event ev = std::move(s.events.front());
			s.events.pop_front();

			if (auto* d = std::get_if<Delivery>(&ev)) {
				auto h = s.on_msg;
				if (!h) { retained.push_back(std::move(ev)); continue; }
				lk.unlock();
				h(std::move(*d));
				lk.lock();
			} else if (auto* r = std::get_if<Receipt>(&ev)) {
				auto h = s.on_rcpt;
				if (!h) continue;
				lk.unlock();
				h(*r);
				lk.lock();
			} else if (auto* g = std::get_if<Datagram>(&ev)) {
				auto h = s.on_dgram;
				if (!h) continue;
				lk.unlock();
				h(*g);
				lk.lock();
			} else if (auto* f = std::get_if<Discovered>(&ev)) {
				auto h = s.on_found;
				if (!h) continue;
				lk.unlock();
				h(*f);
				lk.lock();
			}
		}
	} catch (...) {
		restore();
		throw;
	}
	restore();
}

bool NetworkManager::add_peer(const UID& uid, const std::string& ipv4, std::uint16_t port) {
	Impl& s = *impl_ptr;
	std::error_code ec;
	auto addr = asio::ip::make_address_v4(ipv4, ec);
	if (ec || uid == s.self) return false;
	const asio::ip::udp::endpoint ep(addr, port);
	s.run_on_io([&s, uid, ep] {
		auto p = s.get_or_create_peer(uid);
		{
			std::lock_guard lk(s.mu);
			p->known = true;
			p->ep = ep;
		}
		s.send_ping(ep);  // don't wait for the next heartbeat tick
		return 0;
	});
	return true;
}

bool NetworkManager::peer_alive(const UID& uid) const {
	std::lock_guard lk(impl_ptr->mu);
	auto it = impl_ptr->peers.find(uid);
	return it != impl_ptr->peers.end() && it->second->alive;
}

bool NetworkManager::set_multicast_group(MulticastId id, const std::string& group_ipv4) {
	Impl& s = *impl_ptr;
	std::error_code ec;
	auto addr = asio::ip::make_address_v4(group_ipv4, ec);
	if (ec || !addr.is_multicast()) return false;
	return s.run_on_io([&s, id, addr] { return s.map_group(id, addr); });
}

void NetworkManager::set_multicast_members(MulticastId id, std::vector<UID> members) {
	Impl& s = *impl_ptr;
	s.run_on_io([&s, id, m = std::move(members)]() mutable { s.map_members(id, std::move(m)); return 0; });
}

void NetworkManager::remove_multicast(MulticastId id) {
	Impl& s = *impl_ptr;
	s.run_on_io([&s, id] { s.drop_mapping(id); return 0; });
}
