// imu.h – MPU6050: baslatma, 500 Hz okuma, kalibrasyon, ariza/yeniden baslatma
#pragma once
#include "config.h"

struct Vec3 {
  float x, y, z;
};

struct ImuSample {
  uint32_t t_ms;       // okuma ani (millis)
  float    ax, ay, az; // g
  float    mag;        // |a|, g
  float    gyro_dps;   // |w|, °/s
  bool     axisSat;    // herhangi bir eksen ±16 g tavaninda
};

// Acilista cagrilir: WHO_AM_I kontrolu + register ayarlari.
// Basarisizsa modul ariza durumunda baslar (5 s'de bir yeniden dener).
bool imuBegin();

// SADECE acilista (bloklayan): 2 s ortalama, en fazla 3 deneme.
// Basarisizsa *up = +Z ve false doner.
bool imuCalibrate(Vec3* up);

// Her dongude cagrilir. 2 ms'de bir yeni ornek okur -> true.
// Ariza durumunu ve yeniden baslatmayi da yonetir.
bool imuService(ImuSample* out);

bool imuFaulted();
// Arizadan cikildiysa bir kez true doner (impact durum makinesini sifirlamak icin)
bool imuTakeRecovered();
