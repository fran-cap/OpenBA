// tests/bench/link_stubs_bench.cpp -- what the included tests link and the timed code never reaches
//
// In `unit` other test files define these. FileSystem's two are tests/fuzz/filesystem_stub.cpp (bench.cmake).
#include "ext/registry.h"
#include "io/PackageFile.h"
#include "object/External.h"

#include <cstdlib>

const Ext::Entry* Ext::FindEntry(const char*) {
    std::abort();
}

Object::Base* Object::ExternalList::CreateNewObject() {
    return nullptr;
}

Object::Base* Object::ExternalList::CreateInPlaceObject(void*) {
    return nullptr;
}

Object::Base* IO::PackageFile::CreateNewObject() {
    return nullptr;
}

Object::Base* IO::PackageFile::CreateInPlaceObject(void*) {
    return nullptr;
}
