// Where the network play of games looks for other copies of xenia-pogue.

#ifndef XENIA_POGUE_FINDER_H_
#define XENIA_POGUE_FINDER_H_

#include <memory>
#include <string>

#include "xenia/net/packet_transport.h"

namespace pogue {

// On every network this computer is on, and at the addresses or names in |list|, separated by commas
std::shared_ptr<xe::net::secure::PeerFinder> MakeFinder(std::string list);

}  // namespace pogue

#endif  // XENIA_POGUE_FINDER_H_
