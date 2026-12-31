#ifndef __asiosys__
#define __asiosys__

#ifdef _WIN32
  #ifndef WINDOWS
    #define WINDOWS 1
  #endif
  #ifndef WIN32
    #define WIN32 1
  #endif
  #define NATIVE_INT64 0
  #define IEEE754_64FLOAT 1
  #define ASIO_LITTLE_ENDIAN 1
#endif

#endif // __asiosys__
