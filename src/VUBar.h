/*
 * VUBar.h
 *
 *  Copyright (C) 2019-2026  Armin Joachimsmeyer
 *
 *  This file is part of NeoPatterns https://github.com/ArminJo/NeoPatterns.
 *
 *  NeoPatterns is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/gpl-3.0.html>.
 */

#ifndef _VU_BAR_H
#define _VU_BAR_H

#include <stdint.h>
#include <Print.h>

#define DEFAULT_CALLS_PER_PEAK_DROP    6          // Default value (for 50 ms call delay) to be adapted to real timing or use setCallsPerPeakDrop()

#if !defined(CALLS_PER_PEAK_DROP)
#define CALLS_PER_PEAK_DROP    DEFAULT_CALLS_PER_PEAK_DROP // Default value to be adapted to real timing or use setCallsPerPeakDrop()
#endif

#if !defined(FACTOR_FOR_LOG)
/*
 * The factor to use for the logarithmic scale enabled by flag FLAG_VU_USE_VALUE_LOG
 */
#define FACTOR_FOR_LOG                     M_LOG2E   // Results in a log2 function. E.g. values from 1, 2, 4, 8 to 256 for 8 Pixel
//#define FACTOR_FOR_LOG                   1         // Results in a ln (log e) function
//#define FACTOR_FOR_LOG                   M_LOG10E  // Results in a log10 function
#endif

#define FACTOR_FOR_NO_DAMPENING                 0 // To be used as value for parameter uint8_t aDampingFactorForValue
#define FULL_BAR_VALUE_FOR_NO_SCALING           0 // To be used as value for parameter uint16_t aValueForFullBar

#define FLAG_VU_FIXED_LINEAR_SCALED          0x00 // Default behavior
#define FLAG_VU_PEAK_WAS_PUSHED              0x01 // Internal flag for initial (longer) frame delay (FRAMES_PER_PEAK_DROP_INITIALLY) of falling dot
#define FLAG_VU_USE_AUTO_SCALING             0x02 // Use auto scaling with DampenedMaxValue instead fixed ValueForFullBar
#define FLAG_VU_USE_HIGH_RES_DAMPENING       0x04 // Use high resolution dampening accumulator. Restricts input to 0 - 255.
#define FLAG_VU_USE_VALUE_LOG                0x10 // Generate logarithmic display
#define FLAG_VU_USE_NO_PEAK                  0x20 // No peak computation -> return always 0 for peak
#define FLAG_VU_NEOPIXEL_USE_BAR_32_BIT_COLOR_ARRAY 0x00 // For use of NeoPixelVU. Use 32 bit bar color array instead of a 16 bit one.
#define FLAG_VU_NEOPIXEL_USE_BAR_16_BIT_COLOR_ARRAY 0x40 // For use of NeoPixelVU. Use 16 bit bar color array instead of a 32 bit one.
#define FLAG_VU_NEOPIXEL_USE_BAR_COLOR_ARRAY 0x80 // For use of NeoPixelVU. Use color array instead of a fixed color
#define FLAG_VU_DEFAULT                      FLAG_VU_FIXED_LINEAR_SCALED

#define FLAG_VU_NEOPIXEL_COLOR_ARRAY_MASK (FLAG_VU_NEOPIXEL_USE_BAR_COLOR_ARRAY | FLAG_VU_NEOPIXEL_USE_BAR_16_BIT_COLOR_ARRAY)

class VUBar {
public:
    VUBar();
    VUBar(uint8_t aBarLength, uint8_t aDampingFactorForValue, uint8_t aFlags, uint16_t aValueForFullBar = FULL_BAR_VALUE_FOR_NO_SCALING);
    void init(uint8_t aBarLength, uint8_t aDampingFactorForValue, uint8_t aFlags, uint16_t aValueForFullBar = FULL_BAR_VALUE_FOR_NO_SCALING);
    ~VUBar();

    void setValueForFullBarForFixedScaling(uint16_t aValueForFullBar);
    void setCallsPerPeakDrop(uint8_t aCallsPerPeakDrop);
    uint8_t computeNewSignalHeight(uint16_t aInputValue);
    void computeNewPeakValue(uint8_t aSignalHeight);
    void print(Print *aSerial);
    static void testVU(Print *aSerial);
    void _printBarHeightPlusMinusOne(Print *aSerial, uint16_t aInput);

    bool has32BitColorArray() {
        return (Flags & FLAG_VU_NEOPIXEL_COLOR_ARRAY_MASK) == FLAG_VU_NEOPIXEL_USE_BAR_COLOR_ARRAY;
    }
    bool has16BitColorArray() {
        return (Flags & FLAG_VU_NEOPIXEL_COLOR_ARRAY_MASK) == FLAG_VU_NEOPIXEL_COLOR_ARRAY_MASK;
    }

    uint8_t BarLength;

    uint8_t Flags;

    /*
     * Variables for optional dampening
     */
    uint8_t DampingFactorForValue; // Amount of shifts for dampening. If == FACTOR_FOR_NO_DAMPENING (0) then use value directly and not dampened.
    /*
     *  If no automatic scaling, we can have low values here and with FLAG_VU_USE_HIGH_RES_DAMPENING we use value shift 8 to increase resolution for values 0 to 255
     */
    uint16_t DampenedValue; // Low pass dampened input value or (last) direct input value for non dampening.

    /*
     * Variables used for automatic scaling / gain control.
     *
     * FactorForFullBar is used only for logarithmic scaling.
     * For FACTOR_FOR_LOG set as M_LOG2E we have:
     * 1.0 is the default value to get 1, 2, 3, 4, 5, 6, 7, 8 for input 1, 2, 4, 8, 16, 32, 64, 128 (i.e. position of highest bit set), with 2.0 you get 2, 4, 6, 8
     * M_LOG10E / M_LOG2E (=0.3) is the value to have an effective log10 function, i.e to get 1, 2, 3, 4 for input 10, 100, 1000, 10000
     *
     * ValueForFullBar is used only for fixed scaling. The signal value which results in a full bar. Every value above is clipped.
     *
     * DampenedMaxValueShift8 is maximum input value dampened by factor 256 (shift 8). Only decay is dampened.
     * DampenedMaxValueShift8 is always > BarLength to avoid undesired amplification of small values.
     */
    union {
        float FactorForFullBar;          // For scaling of logarithmic VU. Active if flag FLAG_VU_USE_VALUE_LOG is set
        uint16_t ValueForFullBar;        // Active if flag FLAG_VU_USE_AUTO_SCALING is NOT set
        uint32_t DampenedMaxValueShift8; // For automatic linear scaling. Active if flags FLAG_VU_USE_AUTO_SCALING is set and FLAG_VU_USE_VALUE_LOG is NOT set (default)
    } ScalingForFullBar;

    /*
     * Peak dot control values
     *
     * Peak is the topmost pixel of the bar if value is not decreasing.
     *
     * Every CallsPerPeakDrop call, make the PeakValue pixels drop by 1, except when peak was just pushed, then wait for 2 * CallsPerPeakDrop.
     * Do not use millis() instead, because millis() needs more resources (RAM)
     * and in most environments where the VU Meter is used, the millis interrupt / Timer0 is disabled, since it disturbs the analog reading
     */
    uint8_t CallsPerPeakDrop;   // For delaying dot-falling speed
    uint8_t PeakCallCounter;  // Call counter for delaying dot-falling speed. If peak was changed, PeakCallCounter is known to be 0.
    uint8_t PeakValue;  // current value of falling dot. Range is from 0 to BarLength => PeakValue-1 is the index of the peak pixel.
};

#endif // _VU_BAR_H
