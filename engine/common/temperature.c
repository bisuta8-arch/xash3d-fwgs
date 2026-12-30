/*
 * temperature.c - environment temperature and water phase helpers
 */
#include "common.h"
#include "temperature.h"

static float XASH_TemperatureClamp( float value, float minimum, float maximum )
{
	if( value < minimum ) return minimum;
	if( value > maximum ) return maximum;
	return value;
}

float XASH_WaterBoilingPoint( float pressure_kpa )
{
	/* Antoine equation for water; pressure is constrained to its useful range. */
	float pressure_mmhg = XASH_TemperatureClamp( pressure_kpa, 1.0f, 101.325f ) * 7.50062f;
	float denominator = 8.07131f - log10f( pressure_mmhg );
	float boiling_point = 1730.63f / denominator - 233.426f;

	return XASH_TemperatureClamp( boiling_point, -20.0f, 100.0f );
}

void XASH_TemperatureEvaluate( float temperature_c, float pressure_kpa,
	float humidity, xash_temperature_state_t *state )
{
	if( !state )
		return;

	state->temperature_c = temperature_c;
	state->pressure_kpa = XASH_TemperatureClamp( pressure_kpa, 1.0f, 101.325f );
	state->humidity = XASH_TemperatureClamp( humidity, 0.0f, 1.0f );
	state->freezing_point_c = 0.0f;
	state->boiling_point_c = XASH_WaterBoilingPoint( state->pressure_kpa );

	state->cold_intensity = XASH_TemperatureClamp(
		( 20.0f - temperature_c ) / 40.0f, 0.0f, 1.0f );
	state->heat_intensity = XASH_TemperatureClamp(
		( temperature_c - 25.0f ) / 60.0f, 0.0f, 1.0f );

	if( temperature_c <= state->freezing_point_c )
		state->water_phase = XASH_WATER_SOLID;
	else if( temperature_c >= state->boiling_point_c )
		state->water_phase = XASH_WATER_GAS;
	else
		state->water_phase = XASH_WATER_LIQUID;
}

float XASH_TemperatureApproach( float current, float target,
	float response_rate, float frametime )
{
	float blend;

	if( frametime <= 0.0f || response_rate <= 0.0f )
		return current;

	blend = 1.0f - expf( -response_rate * frametime );
	blend = XASH_TemperatureClamp( blend, 0.0f, 1.0f );
	return current + ( target - current ) * blend;
}
