#include <QGuiApplication>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <iostream>
#include <chrono>

#include "NetworkManager.hpp"

class Controller : public QObject
{
    Q_OBJECT

public:
    explicit Controller(QObject *parent = nullptr)
        : QObject(parent)
    {}

    Q_INVOKABLE void foo()
    {
        std::cout << "Foo called." << std::endl;
    }
};

using namespace std::chrono_literals;

static UID make_uid(std::uint8_t n) { UID u{}; u[0] = n; return u; }
 
static std::span<const std::uint8_t> as_bytes(const std::string& s) {
	return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()};
}
 
static NetworkManager::Config make_config(std::uint8_t id, std::uint16_t port) {
	NetworkManager::Config c;
	c.self = make_uid(id);
	c.bind_address = "127.0.0.1";
	c.port = port;
	c.ping_interval = 200ms;   // faster timers than the defaults so the failure demos finish quickly
	c.peer_timeout = 700ms;
	c.connect_timeout = 500ms;
	c.ack_timeout = 700ms;
	c.backoff_min = 100ms;
	c.backoff_max = 400ms;
	c.max_nack_retries = 2;    // after 2 retries a NACKed message is given up on
	return c;
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Controller cnt;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("_controller"), &cnt);

    const QUrl url(QStringLiteral("qrc:/qt/qml/ZeroTrust/main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);
    engine.load(url);




	// networking test setup - start
	const UID alice_id = make_uid(1), bob_id = make_uid(2);
	NetworkManager alice(make_config(1, 48001));
	auto bob_ptr = std::make_unique<NetworkManager>(make_config(2, 48002));
	NetworkManager& bob = *bob_ptr; 

	// Peers must be added explicitly; heartbeats from unknown UIDs are ignored.
	alice.add_peer(bob_id, "127.0.0.1", 48002);
	bob.add_peer(alice_id, "127.0.0.1", 48001);
 
	int bob_received = 0, alice_received = 0, receipts = 0;
 
	bob.on_message([&](Delivery d) {
		std::string text(d.data().begin(), d.data().end());
		std::printf("[bob]   got message #%llu (type %u): \"%s\"\n",
		            (unsigned long long)d.id().sequence, d.type(), text.c_str());
		d.ack();                      // without an answer, the sender would time out and retry
		++bob_received;
	});
 
	alice.on_message([&](Delivery d) {
		std::string text(d.data().begin(), d.data().end());
		std::printf("[alice] got message (type %u): \"%s\"\n", d.type(), text.c_str());
		d.ack();
		++alice_received;
	});
 
	alice.on_receipt([&](const Receipt& r) {
		std::printf("[alice] receipt for #%llu: %s\n",
		            (unsigned long long)r.id.sequence, r.accepted ? "accepted" : "rejected");
		++receipts;
	});
 
	// Wait until both sides have seen each other's heartbeat.
	std::puts("waiting for peers to find each other...");
	while (!alice.peer_alive(bob_id) || !bob.peer_alive(alice_id)) {
		alice.poll(20ms);
		bob.poll(20ms);
	}
	std::puts("both peers are alive");
 
	// send() returns immediately; delivery happens in the background.
	alice.send(bob_id, 0, as_bytes("hello bob"));
	alice.send(bob_id, 0, as_bytes("second message, delivered after the first"));
	bob.send(alice_id, 0, as_bytes("hello alice"));
	std::puts("queued 3 messages");
 
	// Handlers only run inside poll(), on this thread.
	while (bob_received < 2 || alice_received < 1 || receipts < 2) {
		alice.poll(50ms);
		bob.poll(50ms);
	}
	std::puts("\n===== happy path done, now failures =====");
 
	// ---- helpers for the scenarios --------------------------------------------------------
	// Bob's behaviour is switchable: how many deliveries to refuse, and how.
	enum class Mode { Ack, Nack, Throttle } mode = Mode::Ack;
	int refusals_left = 0, bob_deliveries = 0;
 
	auto install_bob_handler = [&](NetworkManager& b) {
		b.on_message([&](Delivery d) {
			std::string text(d.data().begin(), d.data().end());
			++bob_deliveries;
			if (refusals_left > 0) {
				--refusals_left;
				std::printf("[bob]   \"%s\" -> refusing (%s)\n", text.c_str(), mode == Mode::Nack ? "NACK" : "THROTTLE");
				if (mode == Mode::Nack) d.nack(); else d.throttle();
				return;
			}
			std::printf("[bob]   \"%s\" -> ACK\n", text.c_str());
			d.ack();
		});
	};
	install_bob_handler(bob);
 
	auto run_until = [&](auto done, std::chrono::milliseconds limit = 10s) {
		auto end = std::chrono::steady_clock::now() + limit;
		while (!done() && std::chrono::steady_clock::now() < end) {
			alice.poll(20ms);
			if (bob_ptr) bob_ptr->poll(20ms);
		}
		return done();
	};
 
	alice.on_receipt([&](const Receipt& r) {
		std::printf("[alice] receipt for #%llu: %s\n",
		            (unsigned long long)r.id.sequence % 1000, r.accepted ? "accepted" : "REJECTED (gave up)");
		++receipts;
	});
 
	// 1. NACK twice, then accept: same message is retried with backoff 
	std::puts("\n--- 1. bob NACKs twice, then accepts ---");
	mode = Mode::Nack; refusals_left = 2; bob_deliveries = 0; receipts = 0;
	alice.send(bob_id, 0, as_bytes("please retry me"));
	run_until([&] { return receipts == 1; });
	std::printf("    => delivered %d times, one receipt\n", bob_deliveries);
 
	// 2. NACK forever: sender gives up, next message still goes through 
	std::puts("\n--- 2. bob always NACKs: alice gives up after max_nack_retries ---");
	mode = Mode::Nack; refusals_left = 3; bob_deliveries = 0; receipts = 0;   // exactly 1 try + 2 retries
	alice.send(bob_id, 0, as_bytes("doomed message"));
	alice.send(bob_id, 0, as_bytes("the one after it"));
	run_until([&] { return receipts == 2; });
 
	// 3. THROTTLE: the sender backs off, never gives up 
	std::puts("\n--- 3. bob throttles twice (does not count against the retry limit) ---");
	mode = Mode::Throttle; refusals_left = 2; receipts = 0;
	alice.send(bob_id, 0, as_bytes("too fast"));
	run_until([&] { return receipts == 1; });
 
	// 4. Bob disconnects: messages wait, then flow when he comes back 
	std::puts("\n--- 4. bob goes away; alice queues messages; bob comes back ---");
	bob_ptr.reset();
	run_until([&] { return !alice.peer_alive(bob_id); });
	std::printf("[alice] bob alive? %s\n", alice.peer_alive(bob_id) ? "yes" : "no");
 
	receipts = 0;
	alice.send(bob_id, 0, as_bytes("sent while bob is down #1"));
	alice.send(bob_id, 0, as_bytes("sent while bob is down #2"));
	run_until([&] { return false; }, 1500ms);
	std::printf("[alice] receipts after 1.5s of bob being down: %d (messages are parked, not lost)\n", receipts);
 
	std::puts("[bob]   restarting...");
	bob_ptr = std::make_unique<NetworkManager>(make_config(2, 48002));
	install_bob_handler(*bob_ptr);
	refusals_left = 0;
	bob_ptr->add_peer(alice_id, "127.0.0.1", 48001);
	run_until([&] { return receipts == 2; });
	std::printf("[alice] bob alive again? %s\n", alice.peer_alive(bob_id) ? "yes" : "no");
 
	std::puts("\ndone");
	// networking test setup - end



    return app.exec();
}

#include "main.moc"
