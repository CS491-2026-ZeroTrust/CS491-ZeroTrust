// Two-terminal demo:  ./demo alice 47800   and   ./demo bob 47800   on two machines of one LAN.
// Commands:  scan | pair N | yes | no | send N text
#include "SecureChannel.hpp"

#include <atomic>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

int main(int argc, char** argv) {
	const std::string name = argc > 1 ? argv[1] : "device";
	const auto identity = crypto::Identity::load_or_create(name + ".key");

	NetworkManager::Config cfg;
	cfg.self = identity.uid();
	cfg.name = name;
	if (argc > 2) cfg.port = static_cast<std::uint16_t>(std::stoi(argv[2]));
	NetworkManager net(cfg);
	SecureChannel channel(net, identity, name + ".peers");

	std::vector<UID> list;
	channel.on_discovered([&](const Discovered& d) {
		for (const UID& u : list) if (u == d.uid) return;
		list.push_back(d.uid);
		std::printf("[%zu] %s at %s%s\n", list.size() - 1, d.name.c_str(), d.ipv4.c_str(),
		            channel.is_paired(d.uid) ? " (paired)" : "");
	});
	channel.on_code([](const UID&, const std::string& code) {
		std::printf("Code %s. Same on the other device? (yes/no)\n", code.c_str());
	});
	channel.on_paired([](const UID&, bool ok) { std::puts(ok ? "Paired." : "Pairing failed."); });
	channel.on_message([](Delivery d) {
		std::printf("> %.*s\n", static_cast<int>(d.data().size()), reinterpret_cast<const char*>(d.data().data()));
		d.ack();
	});
	channel.on_receipt([](const Receipt& r) { std::puts(r.accepted ? "(delivered)" : "(refused)"); });

	// A second thread reads the keyboard; SecureChannel itself is only touched by the main thread
	std::mutex mu;
	std::deque<std::string> lines;
	std::atomic<bool> done{false};
	std::thread input([&] {
		for (std::string line; std::getline(std::cin, line);) {
			std::lock_guard lock(mu); // unlocks automatically at the end of the block
			lines.push_back(line);
		}
		done = true;
	});

	net.discover();
	std::cout << "ENTER COMMAND:" << std::endl;
	while (!done) {
		channel.poll(std::chrono::milliseconds(50));
		std::fflush(stdout);
		std::string line;
		{
			std::lock_guard lock(mu);
			if (lines.empty()) continue;
			line = lines.front();
			lines.pop_front();
		}
		std::istringstream in(line);
		std::string cmd;
		std::size_t n = 0;
		in >> cmd;
		if (cmd == "scan") { list.clear(); net.discover(); }
		else if (cmd == "yes") channel.confirm_pairing(true);
		else if (cmd == "no") channel.confirm_pairing(false);
		else if (cmd == "pair" && in >> n && n < list.size()) {
			if (!channel.start_pairing(list[n])) std::puts("busy");
		} else if (cmd == "send" && in >> n && n < list.size()) {
			std::string text;
			std::getline(in >> std::ws, text);
			if (!channel.send(list[n], 1, crypto::to_bytes(text))) std::puts("not paired");
		}
	}
	input.join();
}
