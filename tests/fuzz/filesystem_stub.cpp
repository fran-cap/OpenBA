// ============================================================================
// tests/fuzz/filesystem_stub.cpp -- the FileSystem members a stream target links but never reaches
// ============================================================================
// CompressedFileStream::Close (compressed_stream_write.cpp) closes its file through the FileSystem
// singleton. A target over a memory stream never opens one, so these only satisfy the link; the unit
// suite's own stand-in is in package_file_read_test.cpp. CMakeLists.txt FUZZ_EXTRA_<name> adds this
// file to a target. The packfile targets have a working shim of their own.
// ============================================================================
#include "io/FileSystem.h"

#include <cstdlib>

IO::FileSystem* IO::FileSystem::_singleton = nullptr;

void IO::FileSystem::CloseFile(RtIO::FileInfo&) {
    std::abort();
}
