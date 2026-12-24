#include "finder.h"

#include <netinet/in.h>

#include <utility>
#include <vector>

#include "names.h"
#include "peers.h"
#include "xenia/base/logging.h"

namespace pogue {

namespace {

using xe::net::secure::PeerFinder;
using xe::net::secure::UdpEndpoint;

class Finder final : public PeerFinder {
 public:
  explicit Finder(std::string list) : list_(std::move(list)) {}
  ~Finder() override { Stop(); }

  void Start(uint16_t port, uint16_t ports) override {
    const PeersSetup setup = {list_.c_str(), port, ports, [](const char* line) { XELOGI("Finding others: {}", line); }};
    started_ = peers_start(&setup);
    if (!started_) {
      XELOGE("Finding others: no thread for it");
    }
  }
  void Stop() override {
    if (started_) {
      peers_stop();
      started_ = false;
    }
  }
  void Greet(bool met, const To& to) override { peers_greet(met, Give, const_cast<To*>(&to)); }
  void Broadcast(const To& to) override {
    peers_broadcast(Give, const_cast<To*>(&to));
    // One given by its address may be on a network that keeps broadcasts back. (Nothing of peers.h is called while it gives)
    std::vector<UdpEndpoint> named;
    To keep = [&](const UdpEndpoint& endpoint) { named.push_back(endpoint); };
    peers_named(Give, &keep);
    for (const auto& each : named) {
      if (InBroadcast(each.address)) {
        to(each);
      }
    }
  }
  bool Here(uint32_t address) override { return peers_here(htonl(address)); }
  bool InBroadcast(uint32_t address) override { return peers_in_broadcast(htonl(address)); }
  std::vector<uint8_t> Tell() override {
    std::vector<uint8_t> message(NAMES_MESSAGE);
    message.resize(names_say(message.data()));
    return message;
  }
  void Hear(const xe::net::secure::Mac& from, std::span<const uint8_t> told) override {
    names_hear(ConsoleNumber(from), told.data(), told.size());
  }

 private:
  static void Give(void* user, const sockaddr_in* to) {
    (*static_cast<const To*>(user))({ntohl(to->sin_addr.s_addr), ntohs(to->sin_port)});
  }

  const std::string list_;
  bool started_ = false;
};

}  // namespace

uint64_t ConsoleNumber(const xe::net::secure::Mac& mac) {
  uint64_t number = 0;
  for (const uint8_t byte : mac) {
    number = number << 8 | byte;
  }
  return number;
}

std::shared_ptr<PeerFinder> MakeFinder(std::string list) { return std::make_shared<Finder>(std::move(list)); }

}  // namespace pogue
