// impact.h – serbest dusus / darbe / ters donme durum makinesi (README bolum 5.2–5.3)
#pragma once
#include "config.h"
#include "imu.h"

// up: kalibrasyondaki "yukari" birim vektoru. upValid=false ise (IMU acilista
// yoktu) yukari vektoru ilk durgunlukta otomatik alinir.
void impactBegin(const Vec3& up, bool upValid);

// Her 500 Hz ornekte cagrilir
void impactProcess(const ImuSample& s);

// IMU arizadan donunce: yarim kalan serbest dusus/darbe/durgunluk durumunu sil
void impactReset();

bool impactFlipped();
