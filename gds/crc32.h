/* crc32.h -- CRC-32 (IEEE 802.3), strict C89. */
#ifndef CRC32_H
#define CRC32_H
unsigned long CRC32_Update (unsigned long crc, const unsigned char* buf, long len);
#endif
