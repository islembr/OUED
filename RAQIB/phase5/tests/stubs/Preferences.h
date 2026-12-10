#pragma once
#include <vector>
#include <string.h>
namespace test_store {
static std::vector<unsigned char> blob;
static bool openFails=false,writeFails=false,removeFails=false;
}
class Preferences {
 public:
  bool begin(const char*,bool) { return !test_store::openFails; }
  void end() {}
  size_t getBytesLength(const char*) { return test_store::blob.size(); }
  size_t getBytes(const char*,void* out,size_t size) {
    if(size!=test_store::blob.size())return 0;
    memcpy(out,test_store::blob.data(),size);return size;
  }
  size_t putBytes(const char*,const void* in,size_t size) {
    if(test_store::writeFails)return 0;
    const auto* data=static_cast<const unsigned char*>(in);
    test_store::blob.assign(data,data+size);return size;
  }
  bool isKey(const char*) { return !test_store::blob.empty(); }
  bool remove(const char*) { if(test_store::removeFails)return false;test_store::blob.clear();return true; }
};
