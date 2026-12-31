// "Whose files are these" (firmware/cardputer-zero/src/cm0/user_fs.h), for an
// app that only ever has its own.
#include "user_fs.h"
#include <sys/stat.h>
#include <unistd.h>
namespace cm0 {
const UserIds& invokingUser() { static const UserIds u{"", getuid(), getgid(), false}; return u; }
bool makeUserDirs(const std::string& d) { return mkdir(d.c_str(), 0700) == 0 || access(d.c_str(), W_OK) == 0; }
bool useUserFsIds() { return false; }
}
