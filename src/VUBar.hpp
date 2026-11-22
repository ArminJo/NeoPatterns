/*
 * VUBar.hpp
 *
 * Handles the VU bar generation
 * Supports different dampening values, manual or auto scaling and linear/logarithmic display.
 * With logarithmic default value we get bar length 1, 2, 3, 4, 5, 6, 7, 8 for input 1, 2, 4, 8, 16, 32, 64, 128 (i.e. position of highest bit set)
 * Supports fast peak attack and slow peak decay/drop handling
 *
 *  SUMMARY
 *  You need to install "Adafruit NeoPixel" library under "Tools -> Manage Libraries..." or "Ctrl+Shift+I" -> use "neoPixel" as filter string.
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

#ifndef _VU_BAR_HPP
#define _VU_BAR_HPP

//#define DO_NOT_SUPPORT_AUTO_SCALING // Saves around 90 bytes program space

#include "VUBar.h"
#include <math.h>

// This block must be located after the includes of other *.hpp files
//#define LOCAL_DEBUG // This enables debug output only for this file - only for development
//#define LOCAL_TRACE // This enables trace output only for this file - only for development
#include "LocalDebugLevelStart.h"

VUBar::VUBar() { // @suppress("Class members should be properly initialized")
// All member variables are set by init().
}

/*
 * For FLAG_VU_USE_VALUE_LOG aValueForFullBar it is the input value which gives a full bar.
 * E.g we have max input value (0 to 2047) which would give only max 11 pixel on a 16 pixel bar for log display.
 * To get the full bar, use 2047 or less as aValueForFullBar resulting in a factor of 16/12 (16/11.9993).
 */
VUBar::VUBar(uint8_t aBarLength, uint8_t aDampingFactorForValue, uint8_t aFlags, uint16_t aValueForFullBar) { // @suppress("Class members should be properly initialized")
    init(aBarLength, aDampingFactorForValue, aFlags, aValueForFullBar);
}

void VUBar::init(uint8_t aBarLength, uint8_t aDampingFactorForValue, uint8_t aFlags, uint16_t aValueForFullBar) {
    BarLength = aBarLength;
    Flags = aFlags;
    DampingFactorForValue = aDampingFactorForValue;
    CallsPerPeakDrop = CALLS_PER_PEAK_DROP;
    DampenedValue = 0;
    PeakValue = 0;

#if !defined(DO_NOT_SUPPORT_AUTO_SCALING)
    if ((Flags & (FLAG_VU_USE_AUTO_SCALING | FLAG_VU_USE_VALUE_LOG)) == FLAG_VU_USE_AUTO_SCALING) {
        // We have auto scaling here
        ScalingForFullBar.DampenedMaxValueShift8 = 0;
    } else
#endif
    {
        // fixed scaling here
        setValueForFullBarForFixedScaling(aValueForFullBar);
    }
//    PeakCallCounter = 0; // can be uninitialized, because the first call always pushes the peak
}

VUBar::~VUBar() {
}

void VUBar::setValueForFullBarForFixedScaling(uint16_t aValueForFullBar) {
    if (aValueForFullBar == FULL_BAR_VALUE_FOR_NO_SCALING) {
        if (Flags & FLAG_VU_USE_VALUE_LOG) {
            ScalingForFullBar.FactorForFullBar = 1.0;
        } else {
            ScalingForFullBar.ValueForFullBar = BarLength;
        }
    } else {
        if (Flags & FLAG_VU_USE_VALUE_LOG) {
            ScalingForFullBar.FactorForFullBar = (float) BarLength / ((log(aValueForFullBar) * FACTOR_FOR_LOG) + 1.0);
        } else {
            ScalingForFullBar.ValueForFullBar = aValueForFullBar;
        }
    }
}

void VUBar::setCallsPerPeakDrop(uint8_t aCallsPerPeakDrop) {
    CallsPerPeakDrop = aCallsPerPeakDrop;
}

/*
 * Computes the length of the bar to show and clears / sets the colors of the physical NeoPixel bar.
 * The higher the dampening factor the less agile is the bar.
 * Auto gain / auto scaling is done by using the very high dampened max value as reference for scaling.
 * The scaled value can be used directly or by its logarithms.
 * Scaled output range is from 0 to BarLength
 */
uint8_t VUBar::computeNewSignalHeight(uint16_t aInputValue) {

    /*
     * Handle Dampening
     */
    uint16_t tInputValue = aInputValue; // For no dampening, take value direct
    if (DampingFactorForValue != FACTOR_FOR_NO_DAMPENING) {
        //Compute dampened input value
        if (Flags & FLAG_VU_USE_HIGH_RES_DAMPENING) {
            // Since we have low values here, use fixed point to increase resolution
            if (tInputValue > 255) {
                tInputValue = 255;
            }
            tInputValue = tInputValue << 8;
        }
        // rounding costs 40 bytes
//        DampenedValue += (((tInputValue -(int32_t) DampenedValue)) + (1 << (DampingFactorForValue - 1))) >> DampingFactorForValue;
        DampenedValue += ((tInputValue - (int32_t) DampenedValue)) >> DampingFactorForValue;
        if (Flags & FLAG_VU_USE_HIGH_RES_DAMPENING) {
            tInputValue = DampenedValue >> 8;
        } else {
            tInputValue = DampenedValue;
        }
    } else {
        DampenedValue = tInputValue; // required for printing
    }

    /*
     * Get tValueForFullBar according to optional automatic scaling
     */
    uint16_t tValueForFullBar = ScalingForFullBar.ValueForFullBar;
#if !defined(DO_NOT_SUPPORT_AUTO_SCALING)
    if ((Flags & (FLAG_VU_USE_AUTO_SCALING | FLAG_VU_USE_VALUE_LOG)) == FLAG_VU_USE_AUTO_SCALING) { // Automatic scaling only for non logarithmic scaling
        /*
         * Automatic scaling here
         * Compute maximum value for automatic gain control. It is dampened by value 8 / factor 256 only while decreasing.
         */
        uint32_t tDampenedMaxValueShift8 = ScalingForFullBar.DampenedMaxValueShift8; // local variable saves space :-)
        uint32_t tInputValueShift8 = (uint32_t) tInputValue << 8;
        if (tDampenedMaxValueShift8 < tInputValueShift8) {
            // attack -> get new maximum directly
            tDampenedMaxValueShift8 = tInputValueShift8;
        } else {
            // decay -> compute new dampened maximum value with high resolution
            // We have unsigned arithmetic here and know that tDampenedMaxValueShift8 - tInputValueShift8 > 0
            tDampenedMaxValueShift8 -= (tDampenedMaxValueShift8 - tInputValueShift8) >> 8; // max is greater than input and last 8 is damping factor not resolution shift
        }

        // Lower clipping at BarLength ((tDampenedMaxValueShift8 >> 8) >= BarLength). This avoids amplification of small values.
        if ((uint16_t) (tDampenedMaxValueShift8 >> 8) < BarLength) {
            tDampenedMaxValueShift8 = (uint32_t) BarLength << 8;
        }
        tValueForFullBar = tDampenedMaxValueShift8 >> 8;
        ScalingForFullBar.DampenedMaxValueShift8 = tDampenedMaxValueShift8;
    }
#endif

    uint16_t tNewBarHeight = 0;
    uint16_t tBarLength = BarLength;
    /*
     * Scale and calculate bar height based on scale value
     */
    if (tInputValue > 0) {
        if (!(Flags & FLAG_VU_USE_VALUE_LOG)) {
            /*
             * Linear scaling. Results in 0 to BarLength for 0 to tValueForFullBar
             */
            if (tInputValue >= tValueForFullBar) {
                tNewBarHeight = tBarLength; // full bar, also covers tValueForFullBar == 0
            } else {
                tNewBarHeight = ((uint32_t) tBarLength * tInputValue) / tValueForFullBar;
            }
        } else {
            /*
             * Logarithmic scaling. See example output of testVU() for logarithmic below.
             */
            float tLogOfInputValue = log(tInputValue) * FACTOR_FOR_LOG; // log2(tInputValue) >= 0, since tInputValue > 0
            // +1 to get 1 for input 1. Truncate instead of rounding: result is position of highest bit set.
            // The small epsilon compensates float inaccuracy of log() for exact powers of 2.
            int tBarHeightTemp = ((tLogOfInputValue + 1) * ScalingForFullBar.FactorForFullBar) + 0.00001;
            // Clip value
            if (tBarHeightTemp < 0) {
                tBarHeightTemp = 0;
            }
            // convert to unsigned
            tNewBarHeight = tBarHeightTemp;

#if defined(LOCAL_TRACE)
            Serial.print(F("In="));
            Serial.print(aInputValue);
            Serial.print(F(" log2="));
            Serial.print(tLogOfInputValue);
            Serial.print(F(" | "));
            Serial.println(tNewBarHeight);
#endif
        }
    }

// Clip value. 0 is no pixel, tBarLength is all pixels
    if (tNewBarHeight > tBarLength) {
        tNewBarHeight = tBarLength;
    }
#if defined(LOCAL_DEBUG)
    Serial.print(F("InputValue="));
    Serial.print(aInputValue);
    Serial.print(F(" BarHeight="));
    Serial.print(tNewBarHeight);

    if (Flags & FLAG_VU_USE_HIGH_RES_DAMPENING) {
        Serial.print(F(" DampenedValue>>8="));
        Serial.print(DampenedValue >> 8);
    } else {
        Serial.print(F(" DampenedValue="));
        Serial.print(DampenedValue);
    }

    Serial.print(F(" ScaleValue="));
    if ((Flags & FLAG_VU_USE_VALUE_LOG)) {
        Serial.print(ScalingForFullBar.FactorForFullBar);
    } else if ((Flags & FLAG_VU_USE_AUTO_SCALING)) {
        Serial.print(ScalingForFullBar.DampenedMaxValueShift8 >> 8);
    } else {
        Serial.print(ScalingForFullBar.ValueForFullBar);
    }
    Serial.println();
#endif
    return tNewBarHeight;
}

/*
 * Computes new PeakValue
 * Every CallsPerPeakDrop call, make the PeakValue pixels drop by 1. Except when peak was just pushed, then wait for 2 * CallsPerPeakDrop.
 * Do not use millis() instead, because millis() needs more resources (RAM)
 * and in most environments where the VU Meter is used, the millis interrupt / Timer0 is disabled, since it disturbs the analog reading
 */
void VUBar::computeNewPeakValue(uint8_t aSignalHeight) {
    if (!(Flags & FLAG_VU_USE_NO_PEAK)) {
        uint8_t tPeakCallCounter = PeakCallCounter; // local variable saves space :-)
        tPeakCallCounter++;

        if (aSignalHeight >= PeakValue) {
            PeakValue = aSignalHeight; // Keep 'peak' dot at top
            Flags |= FLAG_VU_PEAK_WAS_PUSHED;
            tPeakCallCounter = 0;
        } else {
            /*
             * Every CallsPerPeakDrop call, make the PeakValue pixels drop by 1, except when peak was just pushed, then wait for 2 * CallsPerPeakDrop.
             */
            if (Flags & FLAG_VU_PEAK_WAS_PUSHED) {
                if (tPeakCallCounter >= (CallsPerPeakDrop * 2)) {
                    Flags &= ~FLAG_VU_PEAK_WAS_PUSHED;
                    tPeakCallCounter = 0;
                    PeakValue--;
                }
            } else {
                if (tPeakCallCounter >= CallsPerPeakDrop) {
                    tPeakCallCounter = 0;
                    if (PeakValue > 0) {
                        PeakValue--;
                    }
                }
            }
        }
        PeakCallCounter = tPeakCallCounter;
#if defined(LOCAL_DEBUG)
        Serial.print(F("PeakValue="));
        Serial.print(PeakValue);
        Serial.println();
#endif
    }
}

/*
 * Print values for Arduino Serial Plotter
 * Do not print newline in order to enable concatenation of print calls
 * Use pointer to HardwareSerial in order to avoid linking of the Serial class if this function is not used
 */
void VUBar::print(Print *aSerial) {
    if (Flags & FLAG_VU_USE_HIGH_RES_DAMPENING) {
        aSerial->print(DampenedValue >> 8);
    } else {
        aSerial->print(DampenedValue);
    }
    aSerial->print(' ');
    if (Flags & FLAG_VU_USE_VALUE_LOG) {
        aSerial->print(ScalingForFullBar.FactorForFullBar);
    } else if (Flags & FLAG_VU_USE_AUTO_SCALING) {
        aSerial->print(ScalingForFullBar.DampenedMaxValueShift8 >> 8);
    } else {
        aSerial->print(ScalingForFullBar.ValueForFullBar);
    }
}

void VUBar::_printBarHeightPlusMinusOne(Print *aSerial, uint16_t aInput) {
    aSerial->print(F("0x"));
    aSerial->print(aInput, HEX);
    if (DampingFactorForValue != FACTOR_FOR_NO_DAMPENING) {
        aSerial->print(F("|0x"));
        aSerial->print(DampenedValue, HEX);
    }
    aSerial->print(F(" -> "));
    aSerial->print(computeNewSignalHeight(aInput));

    aSerial->print(F(", 0x"));
    aSerial->print(aInput - 1, HEX);
    if (DampingFactorForValue != FACTOR_FOR_NO_DAMPENING) {
        aSerial->print(F("|0x"));
        aSerial->print(DampenedValue, HEX);
    }
    aSerial->print(F(" -> "));
    aSerial->print(computeNewSignalHeight(aInput - 1));

    aSerial->print(F(", 0x"));
    aSerial->print(aInput + 1, HEX);
    if (DampingFactorForValue != FACTOR_FOR_NO_DAMPENING) {
        aSerial->print(F("|0x"));
        aSerial->print(DampenedValue, HEX);
    }
    aSerial->print(F(" -> "));
    aSerial->print(computeNewSignalHeight(aInput + 1));
    aSerial->println();
}
/*
 * Generates test output for different configurations
 */
void VUBar::testVU(Print *aSerial) {
    VUBar tVUBar16 = VUBar(16, FACTOR_FOR_NO_DAMPENING, FLAG_VU_FIXED_LINEAR_SCALED, FULL_BAR_VALUE_FOR_NO_SCALING);

    /*
     * Test linear, no dampening, no scaling
        0x0 -> 0, 0xFFFF -> 16, 0x1 -> 1
        0x1 -> 1, 0x0 -> 0, 0x2 -> 2
        0x2 -> 2, 0x1 -> 1, 0x3 -> 3
        0x3 -> 3, 0x2 -> 2, 0x4 -> 4
        0x4 -> 4, 0x3 -> 3, 0x5 -> 5
        0x5 -> 5, 0x4 -> 4, 0x6 -> 6
        0x6 -> 6, 0x5 -> 5, 0x7 -> 7
        0x7 -> 7, 0x6 -> 6, 0x8 -> 8
        0x8 -> 8, 0x7 -> 7, 0x9 -> 9
        0x9 -> 9, 0x8 -> 8, 0xA -> 10
        0xA -> 10, 0x9 -> 9, 0xB -> 11
        0xB -> 11, 0xA -> 10, 0xC -> 12
        0xC -> 12, 0xB -> 11, 0xD -> 13
        0xD -> 13, 0xC -> 12, 0xE -> 14
        0xE -> 14, 0xD -> 13, 0xF -> 15
        0xF -> 15, 0xE -> 14, 0x10 -> 16
        0x10 -> 16, 0xF -> 15, 0x11 -> 16
     */
    aSerial->println();
    aSerial->println(F("Test linear, no dampening, no scaling"));
    uint16_t tInput = 0;
    for (uint8_t i = 0; i <= tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput++;
    }

    /*
     * Test linear, high res dampening 2, no scaling
        0x1|0x0 -> 0, 0x0|0x40 -> 0, 0x2|0x30 -> 0
        0x2|0xA4 -> 0, 0x1|0xFB -> 0, 0x3|0xFC -> 1
        0x3|0x17D -> 1, 0x2|0x1DD -> 1, 0x4|0x1E5 -> 2
        0x4|0x26B -> 2, 0x3|0x2D0 -> 2, 0x5|0x2DC -> 3
        0x5|0x365 -> 3, 0x4|0x3CB -> 3, 0x6|0x3D8 -> 4
        0x6|0x462 -> 4, 0x5|0x4C9 -> 4, 0x7|0x4D6 -> 5
        0x7|0x560 -> 5, 0x6|0x5C8 -> 5, 0x8|0x5D6 -> 6
        0x8|0x660 -> 6, 0x7|0x6C8 -> 6, 0x9|0x6D6 -> 7
        0x9|0x760 -> 7, 0x8|0x7C8 -> 7, 0xA|0x7D6 -> 8
        0xA|0x860 -> 8, 0x9|0x8C8 -> 8, 0xB|0x8D6 -> 9
        0xB|0x960 -> 9, 0xA|0x9C8 -> 9, 0xC|0x9D6 -> 10
        0xC|0xA60 -> 10, 0xB|0xAC8 -> 10, 0xD|0xAD6 -> 11
        0xD|0xB60 -> 11, 0xC|0xBC8 -> 11, 0xE|0xBD6 -> 12
        0xE|0xC60 -> 12, 0xD|0xCC8 -> 12, 0xF|0xCD6 -> 13
        0xF|0xD60 -> 13, 0xE|0xDC8 -> 13, 0x10|0xDD6 -> 14
        0x10|0xE60 -> 14, 0xF|0xEC8 -> 14, 0x11|0xED6 -> 15
        0x11|0xF60 -> 15, 0x10|0xFC8 -> 15, 0x12|0xFD6 -> 16
     */
    aSerial->println();
    aSerial->println(F("Test linear, high res dampening 2, no scaling"));
    tVUBar16.init(16, 2, FLAG_VU_FIXED_LINEAR_SCALED | FLAG_VU_USE_HIGH_RES_DAMPENING, FULL_BAR_VALUE_FOR_NO_SCALING);
    tInput = 1;
    for (uint8_t i = 0; i <= tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput++;
    }

    /*
     * Test linear, no dampening, scaling to 0xFFFF
        0x0 -> 0, 0xFFFF -> 16, 0x1 -> 0
        0x1000 -> 1, 0xFFF -> 0, 0x1001 -> 1
        0x2000 -> 2, 0x1FFF -> 1, 0x2001 -> 2
        0x3000 -> 3, 0x2FFF -> 2, 0x3001 -> 3
        0x4000 -> 4, 0x3FFF -> 3, 0x4001 -> 4
        0x5000 -> 5, 0x4FFF -> 4, 0x5001 -> 5
        0x6000 -> 6, 0x5FFF -> 5, 0x6001 -> 6
        0x7000 -> 7, 0x6FFF -> 6, 0x7001 -> 7
        0x8000 -> 8, 0x7FFF -> 7, 0x8001 -> 8
        0x9000 -> 9, 0x8FFF -> 8, 0x9001 -> 9
        0xA000 -> 10, 0x9FFF -> 9, 0xA001 -> 10
        0xB000 -> 11, 0xAFFF -> 10, 0xB001 -> 11
        0xC000 -> 12, 0xBFFF -> 11, 0xC001 -> 12
        0xD000 -> 13, 0xCFFF -> 12, 0xD001 -> 13
        0xE000 -> 14, 0xDFFF -> 13, 0xE001 -> 14
        0xF000 -> 15, 0xEFFF -> 14, 0xF001 -> 15
     */
    aSerial->println();
    aSerial->println(F("Test linear, no dampening, scaling to 0xFFFF"));
    tVUBar16.init(16, FACTOR_FOR_NO_DAMPENING, FLAG_VU_FIXED_LINEAR_SCALED, 0xFFFF);
    tInput = 0;
    for (uint8_t i = 0; i < tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput += 0x1000;
    }

    /*
     * Test linear, dampening 2, scaling to 0xFFFF
        0x1|0x0 -> 0, 0x0|0x0 -> 0, 0x2|0x0 -> 0
        0x1001|0x0 -> 0, 0x1000|0x400 -> 0, 0x1002|0x700 -> 0
        0x2001|0x940 -> 0, 0x2000|0xEF0 -> 1, 0x2002|0x1334 -> 1
        0x3001|0x1667 -> 1, 0x3000|0x1CCD -> 2, 0x3002|0x2199 -> 2
        0x4001|0x2533 -> 2, 0x4000|0x2BE6 -> 3, 0x4002|0x30EC -> 3
        0x5001|0x34B1 -> 3, 0x5000|0x3B85 -> 4, 0x5002|0x40A3 -> 4
        0x6001|0x447A -> 4, 0x6000|0x4B5B -> 5, 0x6002|0x5084 -> 5
        0x7001|0x5463 -> 5, 0x7000|0x5B4A -> 6, 0x7002|0x6077 -> 6
        0x8001|0x6459 -> 6, 0x8000|0x6B43 -> 7, 0x8002|0x7072 -> 7
        0x9001|0x7456 -> 7, 0x9000|0x7B40 -> 8, 0x9002|0x8070 -> 8
        0xA001|0x8454 -> 8, 0xA000|0x8B3F -> 9, 0xA002|0x906F -> 9
        0xB001|0x9453 -> 9, 0xB000|0x9B3E -> 10, 0xB002|0xA06E -> 10
        0xC001|0xA453 -> 10, 0xC000|0xAB3E -> 11, 0xC002|0xB06E -> 11
        0xD001|0xB453 -> 11, 0xD000|0xBB3E -> 12, 0xD002|0xC06E -> 12
        0xE001|0xC453 -> 12, 0xE000|0xCB3E -> 13, 0xE002|0xD06E -> 13
        0xF001|0xD453 -> 13, 0xF000|0xDB3E -> 14, 0xF002|0xE06E -> 14
        0x1|0xE453 -> 10, 0x0|0xAB3E -> 8, 0x2|0x806E -> 6
     */
    aSerial->println();
    aSerial->println(F("Test linear, dampening 2, scaling to 0xFFFF"));
    tVUBar16.init(16, 2, FLAG_VU_FIXED_LINEAR_SCALED, 0xFFFF);
    tInput = 1;
    for (uint8_t i = 0; i <= tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput += 0x1000;
    }

    /*
     * Test linear, dampening 2, scaling to 0xFFFF starting at dampened 0xFFFF
        0x1|0xFFFF -> 11, 0x0|0xBFFF -> 8, 0x2|0x8FFF -> 6
        0x1001|0x6BFF -> 5, 0x1000|0x54FF -> 4, 0x1002|0x43BF -> 3
        0x2001|0x36CF -> 3, 0x2000|0x311B -> 2, 0x2002|0x2CD4 -> 2
        0x3001|0x299F -> 2, 0x3000|0x2B37 -> 2, 0x3002|0x2C69 -> 2
        0x4001|0x2D4F -> 3, 0x4000|0x31FB -> 3, 0x4002|0x357C -> 3
        0x5001|0x381D -> 3, 0x5000|0x3E16 -> 4, 0x5002|0x4290 -> 4
        0x6001|0x45EC -> 4, 0x6000|0x4C71 -> 5, 0x6002|0x5154 -> 5
        0x7001|0x54FF -> 5, 0x7000|0x5BBF -> 6, 0x7002|0x60CF -> 6
        0x8001|0x649B -> 6, 0x8000|0x6B74 -> 7, 0x8002|0x7097 -> 7
        0x9001|0x7471 -> 7, 0x9000|0x7B55 -> 8, 0x9002|0x807F -> 8
        0xA001|0x845F -> 8, 0xA000|0x8B47 -> 9, 0xA002|0x9075 -> 9
        0xB001|0x9458 -> 9, 0xB000|0x9B42 -> 10, 0xB002|0xA071 -> 10
        0xC001|0xA455 -> 10, 0xC000|0xAB40 -> 11, 0xC002|0xB070 -> 11
        0xD001|0xB454 -> 11, 0xD000|0xBB3F -> 12, 0xD002|0xC06F -> 12
        0xE001|0xC453 -> 12, 0xE000|0xCB3E -> 13, 0xE002|0xD06E -> 13
        0xF001|0xD453 -> 13, 0xF000|0xDB3E -> 14, 0xF002|0xE06E -> 14
        0x1|0xE453 -> 10, 0x0|0xAB3E -> 8, 0x2|0x806E -> 6
     */
    aSerial->println();
    aSerial->println(F("Test linear, dampening 2, scaling to 0xFFFF starting at dampened 0xFFFF"));
    tVUBar16.init(16, 2, FLAG_VU_FIXED_LINEAR_SCALED, 0xFFFF);
    tInput = 1;
    tVUBar16.DampenedValue = 0xFFFF; // force dampened value to high
    for (uint8_t i = 0; i <= tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput += 0x1000;
    }

    /*
     * Test logarithmic, no dampening, no scaling
        0x0 -> 0, 0xFFFF -> 16, 0x1 -> 1
        0x1 -> 1, 0x0 -> 0, 0x2 -> 2
        0x2 -> 2, 0x1 -> 1, 0x3 -> 2
        0x4 -> 3, 0x3 -> 2, 0x5 -> 3
        0x8 -> 4, 0x7 -> 3, 0x9 -> 4
        0x10 -> 5, 0xF -> 4, 0x11 -> 5
        0x20 -> 6, 0x1F -> 5, 0x21 -> 6
        0x40 -> 7, 0x3F -> 6, 0x41 -> 7
        0x80 -> 8, 0x7F -> 7, 0x81 -> 8
        0x100 -> 9, 0xFF -> 8, 0x101 -> 9
        0x200 -> 10, 0x1FF -> 9, 0x201 -> 10
        0x400 -> 11, 0x3FF -> 10, 0x401 -> 11
        0x800 -> 12, 0x7FF -> 11, 0x801 -> 12
        0x1000 -> 13, 0xFFF -> 12, 0x1001 -> 13
        0x2000 -> 14, 0x1FFF -> 13, 0x2001 -> 14
        0x4000 -> 15, 0x3FFF -> 14, 0x4001 -> 15
        0x8000 -> 16, 0x7FFF -> 15, 0x8001 -> 16
     */
    aSerial->println();
    aSerial->println(F("Test logarithmic, no dampening, no scaling"));
    tVUBar16.init(16, FACTOR_FOR_NO_DAMPENING, FLAG_VU_USE_VALUE_LOG, FULL_BAR_VALUE_FOR_NO_SCALING);
    tInput = 0;
    for (uint8_t i = 0; i <= tVUBar16.BarLength; ++i) {
        tVUBar16._printBarHeightPlusMinusOne(aSerial, tInput);
        tInput = (1U << i);
    }
}

#include "LocalDebugLevelEnd.h"
#endif // _VU_BAR_HPP
