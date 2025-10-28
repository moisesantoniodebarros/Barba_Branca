#pragma once

#ifndef ATAQUES_H
#define ATAQUES_H

#include "tipos.h"
#include <cstdint>



class Ataques {
public:
    static void init();
    static void testar_bishop_attacks();
    static void debug_check_first_squares();
    
    static Bitboard get_ataques_bispo(Casa casa, Bitboard ocupadas);
    static Bitboard get_ataques_torre(Casa casa, Bitboard ocupadas);
    static Bitboard get_ataques_dama(Casa casa, Bitboard ocupadas);

    static u64 mask_bishop_attacks(int sq);
    static u64 bishop_attacks_on_the_fly(int sq, u64 occ);
    static u64 set_occupancy_from_index(int index, u64 mask);

    // Helper functions
    static int popcount_u64(u64 x);
    static int bit_scan_forward(u64 b);
    static int bit_scan_reverse(u64 b);

    static void debug_masks_and_magics();
    static bool test_magic(int square, Bitboard magic);
	static void generate_all_magics();
	static void print_magics_formatted();

    //static void debug_table_filling();

    static Bitboard find_magic(int square);

private:

    

    
};

#endif