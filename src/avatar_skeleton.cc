// In place of xenia-edge's avatar_skeleton.cc, which has the console's own avatar skeletons in it. There are no avatars
// here (patches/24-left-off.patch), so nothing asks for one. scripts/prepare.sh puts it among xenia-edge's own files.
#include "xenia/kernel/xam/avatar_skeleton.h"

namespace xe {
namespace kernel {
namespace xam {

std::vector<AvatarBone> ReadAvatarSkeleton(std::span<const uint8_t>) { return {}; }

const std::vector<AvatarBone>& GetAvatarSkeleton(X_SKELETON_VERSION) {
  static const std::vector<AvatarBone> none;
  return none;
}

AvatarBoneScales GetAvatarBoneScales(float, float, X_AVATAR_BODY_TYPE, X_SKELETON_VERSION) { return {}; }

void ConvertAvatarVertexToNxe(X_AVATAR_VERTEX*) {}

}  // namespace xam
}  // namespace kernel
}  // namespace xe
