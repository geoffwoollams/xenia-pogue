// Where the network play of games looks for other copies of xenia-pogue.

#ifndef XENIA_POGUE_FINDER_H_
#define XENIA_POGUE_FINDER_H_

#include <memory>
#include <string>

#include "xenia/net/packet_transport.h"

namespace pogue {

// On every network this computer is on, and at the addresses or names in |list|, separated by commas
std::shared_ptr<xe::net::secure::PeerFinder> MakeFinder(std::string list);

// By which the names of the players on a console are known to be its (names.h)
uint64_t ConsoleNumber(const xe::net::secure::Mac& mac);

}  // namespace pogue

#endif  // XENIA_POGUE_FINDER_H_
