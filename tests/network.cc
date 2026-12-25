// The network that games' consoles are linked by, without a game. Run by tests/run.sh, in a network of its own that has
// 10.9.0.1/24 on an interface like a cable's and 10.8.0.1/24 on one like a VPN's.
//   meet NUMBER OTHERS [LIST]   one console, looking for so many others, which are run elsewhere, at the addresses in LIST too
//   once NUMBER [LIST]          one console that waits for a broadcast, or with LIST one that sends a single one
//   named NUMBER NAME PLAYERS SECONDS   one console with a player's name, that starts as a game does and says what its players
//                               are called at the end
//   ask ADDRESS HEARD OWN       greets a console there from the address OWN, and only answers what it asks at HEARD, not at OWN

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <asio.hpp>

#include "finder.h"
#include "names.h"
#include "xenia/net/packet_transport.h"
#include "xenia/net/xnet.h"

using namespace xe::net;
using asio::ip::udp;
using Bytes = std::vector<uint8_t>;

namespace {

constexpr uint16_t kPort = 36020;
int failed = 0, passed = 0;

void Check(bool good, const char* what) {
  ++(good ? passed : failed);
  if (!good) {
    std::printf("FAILED: %s\n", what);
  }
}

std::unique_ptr<secure::PacketTransport> Open(const secure::Mac& mac) {
  std::string error;
  return secure::OpenUdpTunnelTransport(mac, kPort, {{0xFFFFFFFF, kPort}}, error);
}

Bytes Frame(const secure::Mac& to, const secure::Mac& from, const std::string& text) {
  Bytes frame(to.begin(), to.end());
  frame.insert(frame.end(), from.begin(), from.end());
  frame.insert(frame.end(), {8, 0});
  frame.insert(frame.end(), text.begin(), text.end());
  return frame;
}

Bytes Datagram(const Bytes& frame) {
  Bytes data = {'X', 'E', 'S', 'L'};
  data.insert(data.end(), frame.begin(), frame.end());
  return data;
}

// The UDP ports open here from the tunnel's on
std::vector<uint16_t> Ports() {
  std::vector<uint16_t> ports;
  std::ifstream file("/proc/net/udp");
  std::string line;
  while (std::getline(file, line)) {
    const size_t at = line.find(": ");
    if (at == std::string::npos || line.size() < at + 15) {
      continue;
    }
    const auto port = uint16_t(std::strtoul(line.c_str() + at + 11, nullptr, 16));
    if (port >= kPort && port <= kPort + secure::kOwnPorts) {
      ports.push_back(port);
    }
  }
  std::sort(ports.begin(), ports.end());
  return ports;
}

// Whether |frame| arrives, whatever else does
bool Gets(secure::PacketTransport& transport, const Bytes& frame, int times = 20) {
  Bytes got;
  for (int i = 0; i < times; ++i) {
    if (transport.Receive(got, 25) && got == frame) {
      return true;
    }
  }
  return false;
}

void Ready(secure::PacketTransport& transport) {
  Bytes nothing;
  transport.Use();
  transport.Receive(nothing, 25);
}

void Transports() {
  const secure::Mac a{0, 0x22, 0x48, 1, 1, 1}, b{0, 0x22, 0x48, 2, 2, 2}, c{0, 0x22, 0x48, 3, 3, 3};
  const secure::Mac all{255, 255, 255, 255, 255, 255};
  auto one = Open(a), two = Open(b);
  Bytes got;
  one->Receive(got, 25);
  one->Wake();
  one->Receive(got, 25);
  Check(Ports().empty(), "no port is open before the network is used");
  Ready(*one);
  Ready(*two);
  Check(Ports() == std::vector<uint16_t>{kPort, kPort, kPort + 1, kPort + 2}, "a port shared and one each");

  Check(one->Send(Frame(all, a, "anyone?")) > 0, "a broadcast is sent");
  Check(Gets(*two, Frame(all, a, "anyone?")), "a broadcast arrives");
  Check(!secure::TalkingToOthers(30000), "a broadcast is no match");
  Check(two->Send(Frame(a, b, "me")) > 0, "an answer is sent");
  Check(Gets(*one, Frame(a, b, "me")), "an answer arrives");
  one->Send(Frame(b, a, "hello"));
  Check(Gets(*two, Frame(b, a, "hello")), "and one to that");
  Check(secure::TalkingToOthers(30000), "now it is a match");
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  Check(!secure::TalkingToOthers(50), "a match is over once nothing is said");

  asio::io_context io;
  const auto from = [&](const char* address) {
    udp::socket socket(io, udp::v4());
    socket.bind({asio::ip::make_address_v4(address), 0});
    return socket;
  };
  // (the first one's own port: only one of them gets what is sent to a shared one)
  const udp::endpoint to(asio::ip::make_address_v4("10.9.0.1"), kPort + 1);
  udp::socket near = from("10.9.0.1"), tunnel = from("10.8.0.1");
  const Bytes from_c = Frame(all, c, "c");
  tunnel.send_to(asio::buffer(Datagram(from_c)), to);
  Check(Gets(*one, from_c), "a VPN is heard");
  near.send_to(asio::buffer(Datagram(from_c)), to);
  Check(Gets(*one, from_c), "the local network is heard");

  // What no console sends
  Bytes group = Frame(all, all, "group"), own = Frame(all, a, "own"), large = Frame(all, c, std::string(2000, 'x'));
  Bytes other = Datagram(Frame(all, c, "tag"));
  other[0] = 'Y';
  for (const Bytes& bad : {Datagram(group), Datagram(own), Datagram(large), other, Bytes{}, Bytes{'X'},
                           Bytes{'X', 'E', 'S', 'L'}, Datagram(Bytes(13, 1))}) {
    near.send_to(asio::buffer(bad), to);
  }
  bool any = false;
  for (int i = 0; i < 12; ++i) {
    any |= one->Receive(got, 25);
  }
  Check(!any, "malformed frames are dropped");
  // A console made up for each of many frames leaves room for real ones
  std::mt19937 random(1);
  for (int i = 0; i < 600; ++i) {
    secure::Mac made{0, 1, 2, 3, uint8_t(i >> 8), uint8_t(i)};
    near.send_to(asio::buffer(Datagram(Frame(all, made, "x"))), to);
    one->Receive(got, 5);
  }
  two->Send(Frame(all, b, "still here"));
  Check(Gets(*one, Frame(all, b, "still here"), 60), "real consoles are heard after many made-up ones");
  one->Send(Frame(b, a, "straight"));
  Check(Gets(*two, Frame(b, a, "straight")), "and spoken to");
  Check(one->healthy() && two->healthy(), "both networks still work");
}

std::unique_ptr<XNet> Console(uint8_t number) {
  secure::AssociationConfig config;
  config.broadcast.authentication.fill(7);
  config.broadcast.cipher.fill(9);
  config.mtu = 1500;
  config.freshness_time = [] { return uint64_t(std::chrono::system_clock::now().time_since_epoch().count()); };
  return std::make_unique<XNet>(0xA9FE0100u | number, Open({0, 0x22, 0x48, 9, 9, number}), std::move(config));
}

// Two consoles meet, and go on after a flood of nonsense
void Consoles() {
  auto one = Console(1), two = Console(2);
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  Check(Ports().empty(), "consoles that don't use the network open no port");
  uint32_t error = 0;
  auto from = one->Bind(1000, false, error), to = two->Bind(1000, false, error);
  Check(from && to, "ports are bound");
  const auto meets = [&](uint8_t mark) {
    const uint8_t data[] = {mark, 2, 3};
    for (int i = 0; i < 40; ++i) {
      from->Send({0xFFFFFFFF, 1000}, data, error);
      uint8_t got[64];
      Endpoint source;
      if (to->Receive(got, false, source, 50, error) == 3 && got[0] == mark) {
        return true;
      }
    }
    return false;
  };
  Check(meets(1), "a console finds another");

  asio::io_context io;
  udp::socket socket(io, udp::v4());
  socket.bind({asio::ip::make_address_v4("10.9.0.1"), 0});
  std::mt19937 random(2);
  for (int i = 0; i < 20000; ++i) {
    // Frames that look right for longer and longer
    Bytes data(random() % 200);
    std::generate(data.begin(), data.end(), [&] { return uint8_t(random()); });
    Bytes frame = Frame({0, 0x22, 0x48, 9, 9, 2}, {0, 1, 2, 3, 4, uint8_t(random())}, {data.begin(), data.end()});
    if (i % 2 && frame.size() > 50) {
      frame[14] = 0x45;
      frame[16] = uint8_t((frame.size() - 14) >> 8);
      frame[17] = uint8_t(frame.size() - 14);
      frame[22] = 64;
      frame[23] = 17;
      std::fill_n(frame.begin() + 26, 8, uint8_t(0));
      frame[29] = frame[33] = 1;
      frame[20] = frame[21] = frame[24] = frame[25] = 0;
      uint32_t sum = 0;
      for (int k = 14; k < 34; k += 2) {
        sum += frame[k] << 8 | frame[k + 1];
      }
      sum = ~((sum & 0xFFFF) + (sum >> 16));
      frame[24] = uint8_t(sum >> 8);
      frame[25] = uint8_t(sum);
      frame[34] = frame[36] = 3074 >> 8;
      frame[35] = frame[37] = uint8_t(3074);
      frame[38] = uint8_t((frame.size() - 34) >> 8);
      frame[39] = uint8_t(frame.size() - 34);
      frame[40] = frame[41] = 0;
      if (i % 4 == 3) {
        std::fill_n(frame.begin() + 42, 4, uint8_t(0));
      }
    }
    for (const uint16_t port : {uint16_t(kPort + 1), uint16_t(kPort + 2)}) {
      socket.send_to(asio::buffer(Datagram(frame)), {asio::ip::make_address_v4("10.9.0.1"), port});
    }
    if (i % 100 == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
  Check(meets(4), "and still does after 20000 frames of nonsense");
}

// Consoles on a network without broadcasts hear each other's, small and large
int Meet(uint8_t number, size_t others, const char* list) {
  secure::SetPeerFinder(pogue::MakeFinder(list));
  auto console = Console(number);
  uint32_t error = 0;
  auto socket = console->Bind(1000, false, error);
  std::set<uint8_t> small, large;
  const auto all = [&] { return small.size() == others && large.size() == others; };
  Bytes data(1200, number), got(2000);
  // For 4 s in any case, for the others
  const auto began = std::chrono::steady_clock::now();
  const auto before = [&](int seconds) { return std::chrono::steady_clock::now() - began < std::chrono::seconds(seconds); };
  for (int rounds = 0; before(4) || (before(15) && !all()); ++rounds) {
    socket->Send({0xFFFFFFFF, 1000}, {data.data(), rounds % 2 ? data.size() : 3}, error);
    Endpoint source;
    const int size = socket->Receive(got, false, source, 25, error);
    if (size > 0 && got[0] != number) {
      (size == 3 ? small : large).insert(got[0]);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  std::printf("console %d: %zu others, %zu with large ones\n", number, small.size(), large.size());
  return !all();
}

// What a console broadcasts once, before it has found anybody, still gets to one that was there already
int Once(uint8_t number, const char* list) {
  secure::SetPeerFinder(pogue::MakeFinder(list));
  auto console = Console(number);
  uint32_t error = 0;
  auto socket = console->Bind(1000, false, error);
  if (*list) {
    const Bytes data(3, number);
    socket->Send({0xFFFFFFFF, 1000}, data, error);
    std::this_thread::sleep_for(std::chrono::seconds(2));
    return 0;
  }
  Bytes got(2000);
  bool heard = false;
  for (int i = 0; i < 200 && !heard; ++i) {
    Endpoint source;
    heard = socket->Receive(got, false, source, 25, error) == 3;
  }
  std::printf("a broadcast sent once: %s\n", heard ? "heard" : "lost");
  return !heard;
}

// The names are settled while the game loads, before it uses the network, and stay settled when it does
int Named(uint8_t number, const char* name, int players, int seconds) {
  const secure::Mac mac{0, 0x22, 0x48, 9, 9, number};
  NamesSetup setup = {};
  setup.given = name;
  setup.folder = "/nonexistent";
  setup.id = pogue::ConsoleNumber(mac);
  setup.players = (1u << players) - 1;
  names_start(&setup);
  secure::SetPeerFinder(pogue::MakeFinder(""));
  secure::StartUdpTunnel(mac, kPort, {{0xFFFFFFFF, kPort}}, 30000);
  const auto called = [&] {
    std::string all;
    for (int i = 1; i <= players; ++i) {
      char one[NAMES_LONGEST + 1];
      names_player(i, one);
      all += std::string(i > 1 ? "," : "") + one;
    }
    return all;
  };
  std::this_thread::sleep_for(std::chrono::milliseconds(1500));
  names_told();
  const std::string told = called();
  auto console = Console(number);
  uint32_t error = 0;
  auto socket = console->Bind(1000, false, error);
  std::this_thread::sleep_for(std::chrono::milliseconds(seconds * 1000 - 1500));
  std::printf("%s%s%s\n", called().c_str(), told == called() ? "" : " after the game was told ", told == called() ? "" : told.c_str());
  return told != called() || Ports().empty();
}

// Who doesn't answer what is asked at its own address gets nothing but greetings, whatever the console broadcasts
int Ask(const char* address, const char* heard, const char* own) {
  asio::io_context io;
  // What is asked at the address of other consoles is overheard, at a port that the console greets
  udp::socket socket(io, {asio::ip::make_address_v4(own), kPort + 12}), other(io, {asio::ip::make_address_v4(heard), kPort + 12});
  const udp::endpoint console(asio::ip::make_address_v4(address), kPort);
  Bytes ask = Datagram(Frame({255, 255, 255, 255, 255, 255}, {0, 0x22, 0x48, 9, 9, 99}, {}));
  ask[16] = 0x88;
  ask[17] = 0xB5;
  ask.insert(ask.end(), {1, 'a', 's', 'k', '!'});
  int greetings = 0, others = 0;
  std::set<Bytes> answers;
  socket.non_blocking(true);
  other.non_blocking(true);
  const auto next = [&](udp::socket& from, Bytes& got) {
    got.assign(2000, 0);
    asio::error_code ec;
    udp::endpoint sender;
    got.resize(from.receive_from(asio::buffer(got), sender, 0, ec));
    return !ec;
  };
  const auto greeting = [&](const Bytes& got) { return got.size() == ask.size() && got[16] == 0x88; };
  for (int i = 0; i < 120; ++i) {
    asio::error_code ec;
    if (i % 10 == 0) {
      socket.send_to(asio::buffer(ask), console, 0, ec);
      for (const Bytes& answer : answers) {
        socket.send_to(asio::buffer(answer), console, 0, ec);
      }
    }
    Bytes got;
    while (next(socket, got)) {
      ++(greeting(got) ? greetings : others);
    }
    while (next(other, got)) {
      if (greeting(got) && got[18] == 1) {
        Bytes answer = ask;
        answer[18] = 2;
        std::copy_n(got.begin() + 19, 4, answer.begin() + 19);
        answers.insert(answer);
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  std::printf("who doesn't answer got %d greetings, %d others, and overheard %zu numbers\n", greetings, others, answers.size());
  return !(greetings >= 2 && greetings <= 60 && !others && !answers.empty());
}

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 2 ? argv[1] : "";
  if (mode == "meet") {
    return Meet(uint8_t(std::atoi(argv[2])), argc > 3 ? std::atoi(argv[3]) : 1, argc > 4 ? argv[4] : "");
  }
  if (mode == "once") {
    return Once(uint8_t(std::atoi(argv[2])), argc > 3 ? argv[3] : "");
  }
  if (mode == "named" && argc > 5) {
    return Named(uint8_t(std::atoi(argv[2])), argv[3], std::atoi(argv[4]), std::atoi(argv[5]));
  }
  if (mode == "ask") {
    return Ask(argv[2], argv[3], argv[4]);
  }
  Transports();
  Check(Ports().empty(), "the ports are closed again");
  Consoles();
  std::printf("%d passed, %d failed\n", passed, failed);
  return failed != 0;
}
