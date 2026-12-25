// Changed for Chipisizer: the original file has no sound for this chip.  This one hands it on
// to emu2413, which the library has for the VRC7.

// Game_Music_Emu https://bitbucket.org/mpyne/game-music-emu/

#include "Ym2413_Emu.h"

#include "ext/emu2413.h"

Ym2413_Emu::Ym2413_Emu() : opll( 0 ) { }

Ym2413_Emu::~Ym2413_Emu()
{
	if ( opll )
		OPLL_delete( static_cast<OPLL*>( opll ) );
}

int Ym2413_Emu::set_rate( double sample_rate, double clock_rate )
{
	if ( opll )
		OPLL_delete( static_cast<OPLL*>( opll ) );
	opll = OPLL_new( static_cast<uint32_t>( clock_rate ), static_cast<uint32_t>( sample_rate ) );
	if ( !opll )
		return 1;
	reset();
	return 0;
}

void Ym2413_Emu::reset()
{
	OPLL* const chip = static_cast<OPLL*>( opll );
	OPLL_reset( chip );
	OPLL_setChipType( chip, 0 );
	OPLL_resetPatch( chip, 0 );
	OPLL_setMask( chip, 0 );
}

void Ym2413_Emu::write( int addr, int data )
{
	OPLL_writeReg( static_cast<OPLL*>( opll ), static_cast<uint32_t>( addr ), static_cast<uint8_t>( data ) );
}

void Ym2413_Emu::mute_voices( int mask )
{
	OPLL_setMask( static_cast<OPLL*>( opll ), static_cast<uint32_t>( mask ) );
}

void Ym2413_Emu::run( int pair_count, sample_t* out )
{
	while ( pair_count-- > 0 )
	{
		int const value = OPLL_calc( static_cast<OPLL*>( opll ) );
		for ( int side = 0; side < 2; side++, out++ )
		{
			int const sum = *out + value;
			*out = static_cast<sample_t>( sum < -32768 ? -32768 : sum > 32767 ? 32767 : sum );
		}
	}
}
