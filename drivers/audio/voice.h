// The recognition input has one processed channel and four microphone channels.
// There is one real mono stream on Android. Each of its samples supplies all five.
#pragma once
#include "audio_vdi/audio_types_vdi.h"

static inline bool voiceMic(const AudioSampleAttributesVdi&a){
  const auto&raw=a.rawSampleAttributes;
  return a.sourceType==AUDIO_VDI_INPUT_VOICE_RECOGNITION_TYPE&&a.channelCount==1&&
    a.sampleRate==16000&&a.format==AUDIO_VDI_FORMAT_TYPE_PCM_16_BIT&&
    raw.rawSampleRate==a.sampleRate&&raw.rawFormat==a.format&&__builtin_popcountll(raw.rawChannelLayout)==4;
}

// CaptureFrame expects interleaved samples. CaptureFrameEc interleaves the two
// blocks itself, so leave mono first and put the four-channel block after it.
// Work backwards: the mono input occupies the beginning of the output buffer.
static inline void voiceSamples(uint8_t*p,uint32_t frames,bool separate){
  for(uint32_t i=frames;i-->0;){
    uint8_t lo=p[2*i],hi=p[2*i+1];
    uint32_t first=separate?frames+4*i:5*i;
    for(uint32_t j=0;j<(separate?4u:5u);j++){
      p[2*(first+j)]=lo; p[2*(first+j)+1]=hi;
    }
  }
}
