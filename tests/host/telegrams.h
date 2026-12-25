// Builders for answer telegrams as the heating controller sends them.
// The checksums are local copies of BSB::CRC and BSB::CRC_LPB, which are
// private in the driver.
#ifndef TELEGRAMS_H
#define TELEGRAMS_H

#include <stddef.h>
#include <stdint.h>

#include <vector>

typedef std::vector<uint8_t> Telegram;

// CRC-16/XMODEM, as BSB::CRC.
inline uint16_t crcBsb(const uint8_t* buffer, size_t length) {
  uint16_t crc = 0;
  for (size_t i = 0; i < length; i++) {
    crc ^= uint16_t(buffer[i]) << 8;
    for (int bit = 0; bit < 8; bit++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

// As BSB::CRC_LPB: length is the LPB length byte, i.e. telegram size - 1.
inline uint16_t crcLpb(const uint8_t* buffer, uint8_t length) {
  uint16_t crc = (257 - length) * 256 + length - 2;
  for (uint8_t i = 0; i < length - 1; i++) crc += buffer[i];
  return crc;
}

// Command in natural order, as in an answer (a query swaps the first two bytes).
inline void appendCommand(Telegram& t, uint32_t cmd) {
  t.push_back(cmd >> 24);
  t.push_back(cmd >> 16);
  t.push_back(cmd >> 8);
  t.push_back(cmd);
}

// DC, 0x80|src, dest, length, type, cmd (4 bytes), payload, CRC (2 bytes).
inline Telegram bsbAnswer(uint8_t src, uint8_t dest, uint8_t type, uint32_t cmd,
                          const uint8_t* payload, size_t len) {
  Telegram t = {0xDC, uint8_t(0x80 | src), dest, uint8_t(11 + len), type};
  appendCommand(t, cmd);
  t.insert(t.end(), payload, payload + len);
  uint16_t crc = crcBsb(t.data(), t.size());
  t.push_back(crc >> 8);
  t.push_back(crc & 0xFF);
  return t;
}

// 78, length (size - 1), dest, src, 4 flag bytes, type, cmd (4 bytes), payload,
// checksum (2 bytes). The flag bytes are those BSB::Send() puts in a query;
// the driver does not inspect them.
inline Telegram lpbAnswer(uint8_t src, uint8_t dest, uint8_t type, uint32_t cmd,
                          const uint8_t* payload, size_t len) {
  Telegram t = {0x78, uint8_t(14 + len), dest, src, 0xC0, 0x02, 0x00, 0x14, type};
  appendCommand(t, cmd);
  t.insert(t.end(), payload, payload + len);
  uint16_t crc = crcLpb(t.data(), t[1]);
  t.push_back(crc >> 8);
  t.push_back(crc & 0xFF);
  return t;
}

#endif
