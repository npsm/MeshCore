#pragma once

/**
 * Li-ion Battery percentage calculation using realistic discharge curve
 * Maps battery voltage to percentage based on typical Li-ion discharge characteristics
 * Range: 3300 mV (0%) to 4100 mV (100%)
 * 
 * Also provides time-to-empty (TTE) and time-to-full (TTF) estimates based on
 * observed voltage trends and typical battery behavior.
 */

#include <stdint.h>

// Global variables to track voltage history for time estimation
// These should be reset periodically (e.g., daily) to avoid stale data
static uint16_t last_battery_voltage = 0;
static uint32_t last_voltage_sample_time = 0;
static float estimated_discharge_rate = 0.0f;  // mV per hour
static uint8_t last_battery_percentage = 0;    // Last known battery percentage
static float estimated_percentage_rate = 0.0f; // % per hour (better for time estimation)

/**
 * Convert battery millivolts to percentage using Li-ion discharge curve
 * @param batteryMilliVolts Battery voltage in millivolts
 * @return Battery percentage (0-100)
 */
inline uint8_t getBatteryPercentageFromVoltage(uint16_t batteryMilliVolts) {
  // Li-ion battery discharge curve (typical)
  // These values represent voltage -> percentage mapping for a typical Li-ion cell
  // Based on common Li-ion discharge characteristics
  const uint16_t MIN_VOLTAGE = 3300;  // 0% (cutoff voltage)
  const uint16_t MAX_VOLTAGE = 4100;  // 100% (nominal full charge)
  
  // Discharge curve: non-linear mapping of voltage to capacity
  // The curve is based on typical Li-ion cells: steep drop at end, plateau in middle, steep at full charge
  struct VoltagePoint {
    uint16_t voltage;
    uint8_t percentage;
  };
  
  // Calibrated Li-ion discharge curve (3.3V to 4.1V)
  const VoltagePoint curve[] = {
    {3300, 0},      // 3.30V = 0%
    {3450, 5},      // 3.45V = 5%
    {3550, 10},     // 3.55V = 10%
    {3650, 20},     // 3.65V = 20%
    {3700, 30},     // 3.70V = 30%
    {3750, 40},     // 3.75V = 40%
    {3800, 50},     // 3.80V = 50%
    {3850, 60},     // 3.85V = 60%
    {3900, 70},     // 3.90V = 70%
    {3950, 80},     // 3.95V = 80%
    {4000, 90},     // 4.00V = 90%
    {4100, 100},    // 4.10V = 100%
  };
  const uint8_t curveSize = sizeof(curve) / sizeof(curve[0]);
  
  // Clamp to min/max voltage
  if (batteryMilliVolts <= MIN_VOLTAGE) {
    return 0;
  }
  if (batteryMilliVolts >= MAX_VOLTAGE) {
    return 100;
  }
  
  // Find the two surrounding points in the curve
  for (uint8_t i = 0; i < curveSize - 1; i++) {
    if (batteryMilliVolts >= curve[i].voltage && batteryMilliVolts <= curve[i + 1].voltage) {
      // Linear interpolation between the two points
      uint16_t voltageDiff = curve[i + 1].voltage - curve[i].voltage;
      uint16_t percentDiff = curve[i + 1].percentage - curve[i].percentage;
      uint16_t voltageOffset = batteryMilliVolts - curve[i].voltage;
      
      // Interpolate percentage
      uint8_t percentage = curve[i].percentage + 
                          ((voltageOffset * percentDiff) / voltageDiff);
      return percentage;
    }
  }
  
  // Should not reach here if curve is properly defined
  return 100;
}

/**
 * Update battery voltage tracking for time estimation
 * Call this periodically (e.g., every minute) to track voltage changes
 * 
 * @param currentMilliVolts Current battery voltage in millivolts
 * @param currentTime Current time in milliseconds (from millis())
 */
inline void updateBatteryVoltageTracking(uint16_t currentMilliVolts, uint32_t currentTime) {
  // First, get the current battery percentage using the discharge curve
  uint8_t currentPercentage = getBatteryPercentageFromVoltage(currentMilliVolts);
  
  if (last_voltage_sample_time == 0) {
    // First sample, just initialize
    last_battery_voltage = currentMilliVolts;
    last_battery_percentage = currentPercentage;
    last_voltage_sample_time = currentTime;
    estimated_discharge_rate = 0.0f;
    estimated_percentage_rate = 0.0f;
    return;
  }
  
  // Calculate time elapsed since last sample (in hours)
  uint32_t time_diff_ms = currentTime - last_voltage_sample_time;
  if (time_diff_ms < 60000) {  // Less than 1 minute, don't update
    return;
  }
  
  float time_diff_hours = (float)time_diff_ms / (1000.0f * 3600.0f);
  
  // Calculate voltage change (for reference)
  int16_t voltage_diff = (int16_t)currentMilliVolts - (int16_t)last_battery_voltage;
  
  // Calculate percentage change (better for time estimation)
  int8_t percentage_diff = (int8_t)currentPercentage - (int8_t)last_battery_percentage;
  
  // Update discharge rate (voltage-based for smoothing)
  float new_rate = voltage_diff / time_diff_hours;
  if (estimated_discharge_rate == 0.0f) {
    estimated_discharge_rate = new_rate;
  } else {
    // Exponential moving average: 70% old + 30% new
    estimated_discharge_rate = (estimated_discharge_rate * 0.7f) + (new_rate * 0.3f);
  }
  
  // Update percentage rate (for more accurate time estimation)
  float new_percent_rate = percentage_diff / time_diff_hours;
  if (estimated_percentage_rate == 0.0f) {
    estimated_percentage_rate = new_percent_rate;
  } else {
    // Exponential moving average: 70% old + 30% new
    estimated_percentage_rate = (estimated_percentage_rate * 0.7f) + (new_percent_rate * 0.3f);
  }
  
  last_battery_voltage = currentMilliVolts;
  last_battery_percentage = currentPercentage;
  last_voltage_sample_time = currentTime;
}

/**
 * Estimate time to empty (TTE) in minutes
 * Returns the estimated minutes until battery reaches 0%
 * Uses battery percentage rate for better accuracy
 * 
 * @param currentBatteryPercent Current battery percentage (0-100)
 * @return Estimated minutes to empty (0-32767), or 0 if charging/unknown
 */
inline uint16_t estimateTimeToEmpty(uint8_t currentBatteryPercent) {
  // Only estimate if discharging (negative percentage rate)
  if (estimated_percentage_rate >= -0.1f) {
    return 0;  // Not discharging or rate unknown
  }
  
  // Calculate percentage to empty (from current to 0%)
  float percent_to_empty = (float)currentBatteryPercent;
  
  if (percent_to_empty <= 0) {
    return 0;  // Already at empty
  }
  
  // Calculate time in hours: percent_to_empty / |discharge_rate| (in %/hour)
  float hours_to_empty = percent_to_empty / (-estimated_percentage_rate);
  
  // Convert to minutes and cap at max uint16
  uint16_t minutes_to_empty = (uint16_t)(hours_to_empty * 60.0f);
  if (minutes_to_empty > 32767) {
    minutes_to_empty = 32767;  // Cap at max signed uint16
  }
  
  return minutes_to_empty;
}

/**
 * Estimate time to full (TTF) in minutes (during charging)
 * Returns the estimated minutes until battery reaches 100%
 * Uses battery percentage rate for better accuracy
 * 
 * @param currentBatteryPercent Current battery percentage (0-100)
 * @return Estimated minutes to full (0-32767), or 0 if discharging/unknown
 */
inline uint16_t estimateTimeToFull(uint8_t currentBatteryPercent) {
  // Only estimate if charging (positive percentage rate)
  if (estimated_percentage_rate <= 0.1f) {
    return 0;  // Not charging or rate unknown
  }
  
  // Calculate percentage to full (from current to 100%)
  float percent_to_full = (float)(100 - currentBatteryPercent);
  
  if (percent_to_full <= 0) {
    return 0;  // Already full
  }
  
  // Calculate time in hours: percent_to_full / charge_rate (in %/hour)
  float hours_to_full = percent_to_full / estimated_percentage_rate;
  
  // Convert to minutes and cap at max uint16
  uint16_t minutes_to_full = (uint16_t)(hours_to_full * 60.0f);
  if (minutes_to_full > 32767) {
    minutes_to_full = 32767;  // Cap at max signed uint16
  }
  
  return minutes_to_full;
}
