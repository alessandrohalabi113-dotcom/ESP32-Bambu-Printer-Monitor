#include "msg_assembler.h"
#include <string.h>

namespace pm {

void MsgAssembler::init(char *buf, size_t cap, const char *expectedTopic, Counters *ctr) {
  buf_ = buf; cap_ = cap; topic_ = expectedTopic; topicLen_ = expectedTopic ? strlen(expectedTopic) : 0; ctr_ = ctr;
  reset();
}

void MsgAssembler::reset() { len_ = 0; total_ = 0; inMsg_ = false; discarding_ = false; if (buf_) buf_[0] = 0; }

AsmStatus MsgAssembler::feed(const char *topic, size_t topicLen, const char *data, size_t len, size_t offset, size_t total) {
  if (!buf_ || !data) return AsmStatus::Ignored;
  const bool first = (offset == 0);

  if (first) {
    if (inMsg_ && !discarding_) { if (ctr_) ctr_->rxFragErr++; }       // a new message started before the old one finished
    inMsg_ = true; discarding_ = false; len_ = 0; total_ = total;
    const bool topicOk = topic && topicLen == topicLen_ && memcmp(topic, topic_, topicLen_) == 0;
    AsmStatus drop = AsmStatus::Partial;
    if (!topicOk) {
      if (ctr_) ctr_->rxTopicReject++;
      drop = AsmStatus::DroppedTopic;
    } else if (total > cap_) {
      if (ctr_) { ctr_->rxOversize++; if (total > ctr_->maxMsgBytes) ctr_->maxMsgBytes = (uint32_t)total; }
      drop = AsmStatus::DroppedOversize;
    }
    if (drop != AsmStatus::Partial) {
      discarding_ = true;
      if (len >= total) { inMsg_ = false; discarding_ = false; }       // the whole (rejected) message was in this one chunk
      return drop;
    }
  } else {
    if (!inMsg_) { if (ctr_) ctr_->rxFragErr++; return AsmStatus::DroppedFrag; }      // continuation without a start
    if (discarding_) {
      if (offset + len >= total_) { inMsg_ = false; discarding_ = false; }
      return AsmStatus::Ignored;
    }
    if (offset != len_ || total != total_) {                                         // out of order / changed size
      if (ctr_) ctr_->rxFragErr++;
      inMsg_ = false; len_ = 0;
      if (offset + len < total) { inMsg_ = true; discarding_ = true; total_ = total; }   // swallow the rest of this message
      return AsmStatus::DroppedFrag;
    }
  }

  if (len_ + len > cap_) {                                                            // defensive: must not happen after the total check
    if (ctr_) ctr_->rxOversize++;
    inMsg_ = false; len_ = 0;
    return AsmStatus::DroppedOversize;
  }
  memcpy(buf_ + len_, data, len);
  len_ += len;
  buf_[len_] = 0;
  if (len_ >= total_) {
    inMsg_ = false;
    if (ctr_ && len_ > ctr_->maxMsgBytes) ctr_->maxMsgBytes = (uint32_t)len_;
    return AsmStatus::Complete;
  }
  return AsmStatus::Partial;
}

}  // namespace pm
