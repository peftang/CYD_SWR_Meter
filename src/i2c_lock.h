// i2c_lock.h  -  one I2C bus, used by more than one task
//   CrowPanel: the ADS1115 (SWR task) shares GPIO19/20 with the GT911 touch (UI task).
//   Every I2C transaction (or a group that must not be split) is done under this lock:
//       { I2cLock lock; Wire.beginTransmission(..); ...; }
//   Recursive, so a locked function may call another locked function.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

extern SemaphoreHandle_t i2cMutex;              // created in ipcCreate(), before any task starts

struct I2cLock {
    I2cLock()  { if (i2cMutex) xSemaphoreTakeRecursive(i2cMutex, portMAX_DELAY); }
    ~I2cLock() { if (i2cMutex) xSemaphoreGiveRecursive(i2cMutex); }
    I2cLock(const I2cLock&) = delete;
    I2cLock& operator=(const I2cLock&) = delete;
};
