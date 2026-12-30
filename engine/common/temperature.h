/*
 * temperature.h - environment temperature and water phase helpers
 *
 * This module provides the shared physical model used by the server,
 * client effects and renderer. It does not alter GoldSrc network messages.
 */
#ifndef XASH_TEMPERATURE_H
#define XASH_TEMPERATURE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xash_water_phase_e
{
	XASH_WATER_SOLID = 0,
	XASH_WATER_LIQUID,
	XASH_WATER_GAS
} xash_water_phase_t;

typedef struct xash_temperature_state_s
{
	float temperature_c;
	float pressure_kpa;
	float humidity;
	float freezing_point_c;
	float boiling_point_c;
	float cold_intensity;
	float heat_intensity;
	xash_water_phase_t water_phase;
} xash_temperature_state_t;

/* Calculate water's boiling point at the supplied pressure (kPa). */
float XASH_WaterBoilingPoint( float pressure_kpa );

/* Build a normalized environmental state for pure water and ambient air. */
void XASH_TemperatureEvaluate( float temperature_c, float pressure_kpa,
	float humidity, xash_temperature_state_t *state );

/* Smooth a thermal response toward a target without frame-rate dependence. */
float XASH_TemperatureApproach( float current, float target,
	float response_rate, float frametime );

#ifdef __cplusplus
}
#endif

#endif /* XASH_TEMPERATURE_H */
