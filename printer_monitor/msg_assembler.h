// msg_assembler - re-assembles MQTT messages that the client library delivers in several chunks, and checks
// the topic so one printer's data can never be assigned to the other. Pure C++ (host-tested).
//
// esp-mqtt hands out DATA events as (topic, data, data_len, current_data_offset, total_data_len); the topic is
// only present on the first chunk. Anything that does not fit the buffer, arrives out of order, or belongs to a
// different topic is dropped completely (all of its chunks) and counted.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "pm_types.h"

namespace pm {

enum class AsmStatus : uint8_t {
  Partial = 0,      // chunk stored, more to come
  Complete,         // a whole message is ready: data()/length()
  DroppedTopic,     // topic is not the expected one
  DroppedOversize,  // total_data_len exceeds the buffer
  DroppedFrag,      // chunk offset does not follow the previous chunk
  Ignored           // chunk of a message that is already being discarded
};

class MsgAssembler {
 public:
  // `buf` must have room for cap+1 bytes (a terminating NUL is added).
  void init(char *buf, size_t cap, const char *expectedTopic, Counters *ctr);
  AsmStatus feed(const char *topic, size_t topicLen, const char *data, size_t len, size_t offset, size_t total);
  const char *data() const { return buf_; }
  size_t length() const { return len_; }
  void reset();

 private:
  char *buf_ = nullptr;
  size_t cap_ = 0, len_ = 0, total_ = 0;
  const char *topic_ = nullptr;
  size_t topicLen_ = 0;
  Counters *ctr_ = nullptr;
  bool inMsg_ = false, discarding_ = false;
};

}  // namespace pm
