/*
 * QuickNES - NES emulator core
 * Original author: Shay Green (blargg)
 * https://github.com/libretro/QuickNES_Core
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * MMC5 rewritten with run_until() scanline simulation and proper
 * $5204 read support. Fixes Castlevania III (E) story scroll freeze.
 * $5105's nametable sources 2 (ExRAM) and 3 (fill mode): the PPU's spare
 * nametable pages 2 and 3 hold them. With 8x8 sprites the CHR set written
 * last ($5120-$5127 or $5128-$512B) serves the background and the sprites
 * alike, as on the chip (Castlevania III's intro panels).
 *
 * Fork maintained as part of FRANK NES by Mikhail Matveev.
 * https://rh1.tech | https://github.com/rh1tech/frank-nes
 */

#pragma once

#include "nes_mapper.h"
#include "nes_core.h"
#include <string.h>

/* Copyright (C) 2004-2006 Shay Green. This module is free software; you
can redistribute it and/or modify it under the terms of the GNU Lesser
General Public License as published by the Free Software Foundation; either
version 2.1 of the License, or (at your option) any later version. This
module is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for
more details. You should have received a copy of the GNU Lesser General
Public License along with this module; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA */

#include "blargg_source.h"

/* Scanline timing constants (same as MMC3 in mapper004) */
static int const mmc5_ppu_overclock = 3;
/* MMC5 detects the first scanline at PPU cycle 4 of the first visible scanline. */
static nes_time_t const mmc5_first_scanline = 21 * 341 + 4;
static nes_time_t const mmc5_last_scanline = mmc5_first_scanline + 240 * 341;

struct mmc5_state_t
{
	enum { reg_count = 0x30 };
	uint8_t regs [0x30];
	uint8_t irq_enabled;
};
BOOST_STATIC_ASSERT( sizeof (mmc5_state_t) == 0x31 );

class Mapper005 : public Nes_Mapper, mmc5_state_t {
public:
	Mapper005()
	{
		mmc5_state_t* state = this;
		register_state( state, sizeof *state );
	}

	virtual void reset_state()
	{
		irq_scanline = 0;
		irq_pending = false;
		next_scanline_time = mmc5_first_scanline;
		current_scanline = 0;
		multiplier_a = 0;
		multiplier_b = 0;
		bg_set_last = false;
		memset( exram(), 0, 0x400 );
		regs [0x00] = 2;
		regs [0x01] = 3;
		regs [0x14] = 0x7f;
		regs [0x15] = 0x7f;
		regs [0x16] = 0x7f;
		regs [0x17] = 0x7f;
	}

	virtual void read_state( mapper_state_t const& in )
	{
		Nes_Mapper::read_state( in );
		irq_pending = false;
		next_scanline_time = mmc5_first_scanline;
		current_scanline = 0;
	}

	enum { regs_addr = 0x5100 };

	void start_frame()
	{
		next_scanline_time = mmc5_first_scanline;
		current_scanline = 0;
	}

	/* Simulate scanlines up to the given PPU time.
	 * Check each scanline against irq_scanline. */
	void run_until( nes_time_t end_time )
	{
		if ( !ppu_enabled() )
			return;

		end_time *= mmc5_ppu_overclock;
		while ( next_scanline_time < end_time && next_scanline_time <= mmc5_last_scanline )
		{
			current_scanline++;
			/* MMC5 increments scanline counter and compares on subsequent scanlines */
			if ( irq_scanline && current_scanline == irq_scanline + 1 && !irq_pending )
			{
				irq_pending = true;
			}
			next_scanline_time += 341; /* Nes_Ppu::scanline_len */
		}
	}

	virtual nes_time_t next_irq( nes_time_t present )
	{
		run_until( present );

		if ( !(irq_enabled & 0x80) )
			return no_irq;

		if ( irq_pending )
			return 0;

		if ( !ppu_enabled() || !irq_scanline || irq_scanline >= 240 )
			return no_irq;

		/* Predict when the target scanline will be reached.
		 * IRQ triggers when current_scanline increments to irq_scanline + 1. */
		int remain = (irq_scanline + 1) - current_scanline - 1;
		if ( remain < 0 )
			return no_irq; /* already passed this frame */

		long time = remain * 341L + next_scanline_time;
		if ( time > mmc5_last_scanline )
			return no_irq;

		return time / mmc5_ppu_overclock + 1;
	}

	/* $5204 read: bit 7 = IRQ pending, bit 6 = in-frame.
	 * Reading acknowledges (clears pending). */
	virtual int read( nes_time_t time, nes_addr_t addr )
	{
		if ( addr == 0x5204 )
		{
			run_until( time );
			int result = 0;
			if ( current_scanline > 0 && current_scanline <= 240 )
				result |= 0x40;
			if ( irq_pending )
				result |= 0x80;
			irq_pending = false;
			irq_changed();
			return result;
		}
		if ( addr == 0x5205 )
			return (multiplier_a * multiplier_b) & 0xFF;
		if ( addr == 0x5206 )
			return (multiplier_a * multiplier_b) >> 8;
		/* ExRAM: $5C00-$5FFF — readable in modes 0, 1, 2 */
		if ( addr >= 0x5C00 && addr <= 0x5FFF )
			return exram() [addr - 0x5C00];
		return -1;
	}

	virtual void end_frame( nes_time_t end_time )
	{
		run_until( end_time );
		update_chr_banks();   /* the sprite size may have changed ($2000) */
		start_frame();
	}

	/* Recalculate all CHR bank mappings based on current CHR mode ($5101).
	 *
	 * Sprite banks ($5120-$5127) and BG banks ($5128-$512B) are
	 * mapped according to the bank size selected by the mode register:
	 *   Mode 0: 8KB  — $5127 for sprites, $512B for BG
	 *   Mode 1: 4KB  — $5123/$5127 for sprites, $512B for BG
	 *   Mode 2: 2KB  — $5121/$5123/$5125/$5127 for sprites, $5129/$512B for BG
	 *   Mode 3: 1KB  — $5120-$5127 for sprites, $5128-$512B for BG
	 */
	void update_chr_banks()
	{
		int mode = regs [0x01] & 3;

		/* 8x8 sprites: one set for everything, the one written last */
		if ( !(emu().ppu.w2000 & 0x20) )
		{
			update_chr_banks_one( mode, bg_set_last );
			return;
		}

		switch ( mode )
		{
		case 0: /* 8KB */
			set_chr_bank( 0x0000, bank_8k, regs [0x27] );
			set_chr_bank_bg( 0x0000, bank_8k, regs [0x2b] );
			break;

		case 1: /* 4KB */
			set_chr_bank( 0x0000, bank_4k, regs [0x23] );
			set_chr_bank( 0x1000, bank_4k, regs [0x27] );
			set_chr_bank_bg( 0x0000, bank_4k, regs [0x2b] );
			set_chr_bank_bg( 0x1000, bank_4k, regs [0x2b] );
			break;

		case 2: /* 2KB */
			set_chr_bank( 0x0000, bank_2k, regs [0x21] );
			set_chr_bank( 0x0800, bank_2k, regs [0x23] );
			set_chr_bank( 0x1000, bank_2k, regs [0x25] );
			set_chr_bank( 0x1800, bank_2k, regs [0x27] );
			set_chr_bank_bg( 0x0000, bank_2k, regs [0x29] );
			set_chr_bank_bg( 0x0800, bank_2k, regs [0x2b] );
			set_chr_bank_bg( 0x1000, bank_2k, regs [0x29] );
			set_chr_bank_bg( 0x1800, bank_2k, regs [0x2b] );
			break;

		case 3: /* 1KB */
			for ( int i = 0; i < 4; i++ )
				set_chr_bank( i * 0x400, bank_1k, regs [0x20 + i] );
			for ( int i = 0; i < 4; i++ )
				set_chr_bank( 0x1000 + i * 0x400, bank_1k, regs [0x24 + i] );
			for ( int i = 0; i < 4; i++ ) {
				set_chr_bank_bg( i * 0x400, bank_1k, regs [0x28 + i] );
				set_chr_bank_bg( 0x1000 + i * 0x400, bank_1k, regs [0x28 + i] );
			}
			break;
		}
	}

	/* every pattern table address from the sprite set ($5120-$5127) or the
	 * background set ($5128-$512B), for sprites and background alike */
	void update_chr_banks_one( int mode, bool bg )
	{
		int bank [8];
		for ( int i = 0; i < 8; i++ )
			bank [i] = bg ? regs [0x28 + (i & 3)] : regs [0x20 + i];
		static bank_size_t const size [4] = { bank_8k, bank_4k, bank_2k, bank_1k };
		int const n = 1 << mode, step = 0x2000 >> mode;
		for ( int i = 0; i < n; i++ )
		{
			/* the register of each slot: the last of its group (8KB: $5127, 4KB: $5123/$5127 ...) */
			int r = bg ? bank [(i * (8 >> mode) + (8 >> mode) - 1) & 3] : bank [i * (8 >> mode) + (8 >> mode) - 1];
			set_chr_bank( i * step, size [mode], r );
			set_chr_bank_bg( i * step, size [mode], r );
		}
	}

	virtual bool write_intercepted( nes_time_t time, nes_addr_t addr, int data )
	{
		int reg = addr - regs_addr;
		if ( (unsigned) reg < reg_count )
		{
			regs [reg] = data;
			switch ( reg )
			{
			case 0x01: /* CHR mode — remap all CHR banks */
				update_chr_banks();
				break;

			case 0x05: /* each of the 4 nametables: CIRAM 0/1, ExRAM (page 2), fill (page 3) */
				mirror_manual( data & 3, data >> 2 & 3,
						data >> 4 & 3, data >> 6 & 3 );
				break;

			case 0x06: /* fill tile */
			case 0x07: /* fill colour */
				update_fill( time );
				break;

			case 0x15:
				set_prg_bank( 0x8000, bank_16k, data >> 1 & 0x3f );
				break;

			case 0x16:
				set_prg_bank( 0xC000, bank_8k, data & 0x7f );
				break;

			case 0x17:
				set_prg_bank( 0xE000, bank_8k, data & 0x7f );
				break;

			case 0x20: case 0x21: case 0x22: case 0x23:
			case 0x24: case 0x25: case 0x26: case 0x27:
			case 0x28: case 0x29: case 0x2a: case 0x2b:
				bg_set_last = reg >= 0x28;
				update_chr_banks();
				break;
			}
		}
		else if ( addr == 0x5203 )
		{
			run_until( time );
			irq_scanline = data;
			irq_changed();
		}
		else if ( addr == 0x5204 )
		{
			run_until( time );
			irq_enabled = data;
			if ( !(data & 0x80) )
				irq_pending = false;
			irq_changed();
		}
		else if ( addr == 0x5205 )
		{
			multiplier_a = data;
		}
		else if ( addr == 0x5206 )
		{
			multiplier_b = data;
		}
		else if ( addr >= 0x5C00 && addr <= 0x5FFF )
		{
			/* ExRAM: writable in mode 2, cleared to 0 in mode 0/1 during rendering */
			emu().ppu.render_bg_until( time );   /* it may be a nametable on screen */
			exram() [addr - 0x5C00] = data;
		}
		else
		{
			return false;
		}

		return true;
	}

	void apply_mapping()
	{
		static unsigned char prg_list [] = { 0x05, 0x15, 0x16, 0x17 };

		enable_sram();
		enable_mmc5_chr_split();
		for ( int i = 0; i < (int) sizeof prg_list; i++ )
			write_intercepted( 0, regs_addr + prg_list [i], regs [prg_list [i]] );
		update_chr_banks();
		update_fill( 0 );
		intercept_writes( 0x5100, 0x200 );
		intercept_writes( 0x5C00, 0x400 ); /* ExRAM writes */
		intercept_reads( 0x5200, 0x100 );
		intercept_reads( 0x5C00, 0x400 );  /* ExRAM reads */
		start_frame();
	}

	virtual void write( nes_time_t, nes_addr_t, int ) { }

	/* ExRAM is the PPU's nametable page 2, so $5105 can show it */
	uint8_t* exram() { return emu().ppu.impl->nt_ram + 0x800; }

	/* fill mode: nametable page 3, every tile $5106 and every colour $5107 */
	void update_fill( nes_time_t time )
	{
		if ( time )
			emu().ppu.render_bg_until( time );
		uint8_t* fill = emu().ppu.impl->nt_ram + 0xC00;
		memset( fill, regs [0x06], 0x3C0 );
		memset( fill + 0x3C0, (regs [0x07] & 3) * 0x55, 0x40 );
	}

	uint8_t irq_scanline;
	bool irq_pending;
	nes_time_t next_scanline_time;
	int current_scanline;
	uint8_t multiplier_a;
	uint8_t multiplier_b;
	bool bg_set_last;   /* $5128-$512B written after $5120-$5127 */
};
