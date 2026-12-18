#ifndef MOZC_ZENZ_ZENZ_UNIX_SOCKET_PATH_H_
#define MOZC_ZENZ_ZENZ_UNIX_SOCKET_PATH_H_

#include <string>

#include "absl/strings/string_view.h"

namespace mozc {
namespace zenz {

// Returns the per-user directory reserved for the local Zenz scorer socket.
// The experimental Linux POSIX scorer uses a validated XDG_RUNTIME_DIR in a
// dedicated mozkey-ibg-zenz directory; Linux production uses the fork's
// separate named-pipe endpoint. An invalid runtime root disables this optional
// endpoint (no implicit /tmp fallback). macOS uses a mozkey-ibg-zenz directory
// below the validated per-user _CS_DARWIN_USER_TEMP_DIR, never /tmp. The scorer
// creates and validates the child directory before binding.
std::string GetZenzUnixSocketDirectory();

// Returns the deterministic Unix-domain socket path shared by mozc_server and
// mozc_zenz_scorer. Returns an empty string on unsupported platforms or when
// the generated path cannot fit in sockaddr_un::sun_path.
std::string GetZenzUnixSocketPath();

// Returns true when |socket_path| can be represented by the native Unix-domain
// socket address structure without truncation.
bool IsValidZenzUnixSocketPath(absl::string_view socket_path);

}  // namespace zenz
}  // namespace mozc

#endif  // MOZC_ZENZ_ZENZ_UNIX_SOCKET_PATH_H_
