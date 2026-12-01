// buzzer.h – non-blocking ses siralayici, oncelikli
#pragma once
#include <cstdint>
#include <cstddef>

// Sira = oncelik (buyuk olan kucugu keser):
// SIREN > DENY > ACCEPT > WARN > TIMEOUT > BOOT
enum Sound : uint8_t {
  SND_NONE = 0,
  SND_BOOT,
  SND_TIMEOUT,
  SND_WARN,
  SND_ACCEPT,
  SND_DENY,
  SND_SIREN,
};

void  buzzerBegin();
void  buzzerUpdate();              // ana dongunun her turunda cagirin
// Daha oncelikli bir ses caliyorsa istek yok sayilir ve false doner.
bool  buzzerPlay(Sound s);
void  buzzerStop(Sound s);         // sadece o ses caliyorsa susturur
Sound buzzerCurrent();
