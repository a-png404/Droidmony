// c++ -std=c++17 tests/voice.cc -o /tmp/voice && /tmp/voice
#include "../drivers/audio/voice.h"
#include <cassert>
#include <vector>

static void check(uint32_t frames,bool separate){
  std::vector<uint8_t> data(frames*10+2,0xab);
  uint8_t*p=data.data()+1;
  for(uint32_t i=0;i<frames;i++){ p[2*i]=uint8_t(i); p[2*i+1]=uint8_t(255-i); }
  voiceSamples(p,frames,separate);
  for(uint32_t i=0;i<frames*5;i++){
    uint32_t sample=separate?(i<frames?i:(i-frames)/4):i/5;
    assert(p[2*i]==uint8_t(sample)&&p[2*i+1]==uint8_t(255-sample));
  }
  assert(data.front()==0xab&&data.back()==0xab);
}
int main(){
  AudioSampleAttributesVdi a{};
  a.sourceType=AUDIO_VDI_INPUT_VOICE_RECOGNITION_TYPE; a.channelCount=1;
  a.sampleRate=16000; a.format=AUDIO_VDI_FORMAT_TYPE_PCM_16_BIT;
  assert(!voiceMic(a));
  a.rawSampleAttributes={a.format,a.sampleRate,0x33};
  assert(voiceMic(a));
  a.sourceType=AUDIO_VDI_INPUT_CAMCORDER_TYPE; assert(!voiceMic(a));
  a.sourceType=AUDIO_VDI_INPUT_VOICE_RECOGNITION_TYPE;
  a.rawSampleAttributes.rawChannelLayout=3; assert(!voiceMic(a));
  a.rawSampleAttributes.rawChannelLayout=0x33;
  a.rawSampleAttributes.rawSampleRate=48000; assert(!voiceMic(a));
  for(uint32_t n:{0,1,64,320,4096}){ check(n,false); check(n,true); }
}
