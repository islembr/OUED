#pragma once
// Host-only backend adapter. Actual haris_protocol.h canonicalization and JSON
// remain unchanged. CNG performs real SHA-256 HMAC; no production key is used.
#ifndef NOMINMAX
#define NOMINMAX 1
#endif
#include <windows.h>
#include <bcrypt.h>
#include <vector>
constexpr int MBEDTLS_MD_SHA256=6;
struct mbedtls_md_info_t {};
inline const mbedtls_md_info_t* mbedtls_md_info_from_type(int) {
  static mbedtls_md_info_t info;return &info;
}
inline int mbedtls_md_hmac(const mbedtls_md_info_t*,const unsigned char* key,size_t keySize,
                         const unsigned char* data,size_t size,unsigned char* out) {
  BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
  if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,BCRYPT_ALG_HANDLE_HMAC_FLAG)<0)return -1;
  DWORD objectSize=0,received=0;
  NTSTATUS status=BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectSize),sizeof(objectSize),&received,0);
  std::vector<unsigned char> object(objectSize);
  if(status>=0)status=BCryptCreateHash(alg,&hash,object.data(),objectSize,const_cast<PUCHAR>(key),ULONG(keySize),0);
  if(status>=0)status=BCryptHashData(hash,const_cast<PUCHAR>(data),ULONG(size),0);
  if(status>=0)status=BCryptFinishHash(hash,out,32,0);
  if(hash)BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(alg,0);
  return status>=0?0:-1;
}
