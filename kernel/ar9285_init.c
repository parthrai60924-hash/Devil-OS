#include "ar9285_init.h"
#include "ar9285_cal.h"
/* Program the validated EEPROM station address without altering mode flags.
 * AR9002 STA_ID0/STA_ID1, as documented in ath9k reg.h. */
static int program_station_mac(const ar9285_reset_io *io,const ar9285_info *b){
    uint32_t lo=(uint32_t)b->mac[0]|((uint32_t)b->mac[1]<<8)|
        ((uint32_t)b->mac[2]<<16)|((uint32_t)b->mac[3]<<24);
    uint32_t hi=(uint32_t)b->mac[4]|((uint32_t)b->mac[5]<<8);
    uint32_t old=io->read(io->ctx,0x8004);
    if(old==UINT32_MAX||io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u))return 0;
    hi|=old&0xffff0000u;
    io->write(io->ctx,0x8000,lo);
    io->write(io->ctx,0x8004,hi);
    return io->read(io->ctx,0x8000)==lo&&io->read(io->ctx,0x8004)==hi;
}
/* Selected AR9285 1.2 2 GHz HT20 digital PHY register data.
 * Source: Linux ath9k ar9002_initvals.h, Atheros Communications Inc.
 * Digital tables exclude analog, MAC, bus-control and activation registers;
 * analog and gain defaults are applied separately under RF bus ownership. */
static const uint32_t phy_ini_0[][2]={
    {0x9804,0x300u},
    {0x9820,0x2020200u},
    {0x9824,0x1000e0eu},
    {0x9828,0xa020001u},
    {0x9834,0xe0eu},
    {0x9838,0x7u},
    {0x9840,0x206a012eu},
    {0x9844,0x3721620u},
    {0x9848,0x1053u},
    {0xa848,0x1053u},
    {0x9850,0x6d4000e2u},
    {0x9858,0x7ec84d2eu},
    {0x985c,0x3137605eu},
    {0x9860,0x58d20u},
    {0x9864,0x1ce00u},
    {0x9868,0x5ac640d0u},
    {0x986c,0x6903881u},
    {0x9914,0x898u},
    {0x9918,0xbu},
    {0x9924,0xd00a800du},
    {0x9944,0xffbc1020u},
    {0x9960,0x0u},
    {0x9964,0x0u},
    {0x99b8,0x421cu},
    {0x99bc,0xc00u},
    {0x99c0,0x5eea6d4u},
    {0x99c4,0x6336f77u},
    {0x99c8,0x6af6532fu},
    {0x99cc,0x8f186c8u},
    {0x99d0,0x46384u},
    {0x99d4,0x0u},
    {0x99d8,0x0u},
    {0x9a00,0x58084u},
    {0x9a04,0x58088u},
    {0x9a08,0x5808cu},
    {0x9a0c,0x58100u},
    {0x9a10,0x58104u},
    {0x9a14,0x58108u},
    {0x9a18,0x5810cu},
    {0x9a1c,0x58110u},
    {0x9a20,0x58114u},
    {0x9a24,0x58180u},
    {0x9a28,0x58184u},
    {0x9a2c,0x58188u},
    {0x9a30,0x5818cu},
    {0x9a34,0x58190u},
    {0x9a38,0x58194u},
    {0x9a3c,0x581a0u},
    {0x9a40,0x5820cu},
    {0x9a44,0x581a8u},
    {0x9a48,0x58284u},
    {0x9a4c,0x58288u},
    {0x9a50,0x58224u},
    {0x9a54,0x58290u},
    {0x9a58,0x58300u},
    {0x9a5c,0x58304u},
    {0x9a60,0x58308u},
    {0x9a64,0x5830cu},
    {0x9a68,0x58380u},
    {0x9a6c,0x58384u},
    {0x9a70,0x68700u},
    {0x9a74,0x68704u},
    {0x9a78,0x68708u},
    {0x9a7c,0x6870cu},
    {0x9a80,0x68780u},
    {0x9a84,0x68784u},
    {0x9a88,0x78b00u},
    {0x9a8c,0x78b04u},
    {0x9a90,0x78b08u},
    {0x9a94,0x78b0cu},
    {0x9a98,0x78b80u},
    {0x9a9c,0x78b84u},
    {0x9aa0,0x78b88u},
    {0x9aa4,0x78b8cu},
    {0x9aa8,0x78b90u},
    {0x9aac,0xcaf80u},
    {0x9ab0,0xcaf84u},
    {0x9ab4,0xcaf88u},
    {0x9ab8,0xcaf8cu},
    {0x9abc,0xcaf90u},
    {0x9ac0,0xdb30cu},
    {0x9ac4,0xdb310u},
    {0x9ac8,0xdb384u},
    {0x9acc,0xdb388u},
    {0x9ad0,0xdb324u},
    {0x9ad4,0xeb704u},
    {0x9ad8,0xeb6a4u},
    {0x9adc,0xeb6a8u},
    {0x9ae0,0xeb710u},
    {0x9ae4,0xeb714u},
    {0x9ae8,0xeb720u},
    {0x9aec,0xeb724u},
    {0x9af0,0xeb728u},
    {0x9af4,0xeb72cu},
    {0x9af8,0xeb7a0u},
    {0x9afc,0xeb7a4u},
    {0x9b00,0xeb7a8u},
    {0x9b04,0xeb7b0u},
    {0x9b08,0xeb7b4u},
    {0x9b0c,0xeb7b8u},
    {0x9b10,0xeb7a5u},
    {0x9b14,0xeb7a9u},
    {0x9b18,0xeb7adu},
    {0x9b1c,0xeb7b1u},
    {0x9b20,0xeb7b5u},
    {0x9b24,0xeb7b9u},
    {0x9b28,0xeb7c5u},
    {0x9b2c,0xeb7c9u},
    {0x9b30,0xeb7d1u},
    {0x9b34,0xeb7d5u},
    {0x9b38,0xeb7d9u},
    {0x9b3c,0xeb7c6u},
    {0x9b40,0xeb7cau},
    {0x9b44,0xeb7ceu},
    {0x9b48,0xeb7d2u},
    {0x9b4c,0xeb7d6u},
    {0x9b50,0xeb7c3u},
    {0x9b54,0xeb7c7u},
    {0x9b58,0xeb7cbu},
    {0x9b5c,0xeb7cfu},
    {0x9b60,0xeb7d7u},
    {0x9b64,0xeb7dbu},
    {0x9b68,0xeb7dbu},
    {0x9b6c,0xeb7dbu},
    {0x9b70,0xeb7dbu},
    {0x9b74,0xeb7dbu},
    {0x9b78,0xeb7dbu},
    {0x9b7c,0xeb7dbu},
    {0x9b80,0xeb7dbu},
    {0x9b84,0xeb7dbu},
    {0x9b88,0xeb7dbu},
    {0x9b8c,0xeb7dbu},
    {0x9b90,0xeb7dbu},
    {0x9b94,0xeb7dbu},
    {0x9b98,0xeb7dbu},
    {0x9b9c,0xeb7dbu},
    {0x9ba0,0xeb7dbu},
    {0x9ba4,0xeb7dbu},
    {0x9ba8,0xeb7dbu},
    {0x9bac,0xeb7dbu},
    {0x9bb0,0xeb7dbu},
    {0x9bb4,0xeb7dbu},
    {0x9bb8,0xeb7dbu},
    {0x9bbc,0xeb7dbu},
    {0x9bc0,0xeb7dbu},
    {0x9bc4,0xeb7dbu},
    {0x9bc8,0xeb7dbu},
    {0x9bcc,0xeb7dbu},
    {0x9bd0,0xeb7dbu},
    {0x9bd4,0xeb7dbu},
    {0x9bd8,0xeb7dbu},
    {0x9bdc,0xeb7dbu},
    {0x9be0,0xeb7dbu},
    {0x9be4,0xeb7dbu},
    {0x9be8,0xeb7dbu},
    {0x9bec,0xeb7dbu},
    {0x9bf0,0xeb7dbu},
    {0x9bf4,0xeb7dbu},
    {0x9bf8,0xeb7dbu},
    {0x9bfc,0xeb7dbu},
    {0xaa00,0x58084u},
    {0xaa04,0x58088u},
    {0xaa08,0x5808cu},
    {0xaa0c,0x58100u},
    {0xaa10,0x58104u},
    {0xaa14,0x58108u},
    {0xaa18,0x5810cu},
    {0xaa1c,0x58110u},
    {0xaa20,0x58114u},
    {0xaa24,0x58180u},
    {0xaa28,0x58184u},
    {0xaa2c,0x58188u},
    {0xaa30,0x5818cu},
    {0xaa34,0x58190u},
    {0xaa38,0x58194u},
    {0xaa3c,0x581a0u},
    {0xaa40,0x5820cu},
    {0xaa44,0x581a8u},
    {0xaa48,0x58284u},
    {0xaa4c,0x58288u},
    {0xaa50,0x58224u},
    {0xaa54,0x58290u},
    {0xaa58,0x58300u},
    {0xaa5c,0x58304u},
    {0xaa60,0x58308u},
    {0xaa64,0x5830cu},
    {0xaa68,0x58380u},
    {0xaa6c,0x58384u},
    {0xaa70,0x68700u},
    {0xaa74,0x68704u},
    {0xaa78,0x68708u},
    {0xaa7c,0x6870cu},
    {0xaa80,0x68780u},
    {0xaa84,0x68784u},
    {0xaa88,0x78b00u},
    {0xaa8c,0x78b04u},
    {0xaa90,0x78b08u},
    {0xaa94,0x78b0cu},
    {0xaa98,0x78b80u},
    {0xaa9c,0x78b84u},
    {0xaaa0,0x78b88u},
    {0xaaa4,0x78b8cu},
    {0xaaa8,0x78b90u},
    {0xaaac,0xcaf80u},
    {0xaab0,0xcaf84u},
    {0xaab4,0xcaf88u},
    {0xaab8,0xcaf8cu},
    {0xaabc,0xcaf90u},
    {0xaac0,0xdb30cu},
    {0xaac4,0xdb310u},
    {0xaac8,0xdb384u},
    {0xaacc,0xdb388u},
    {0xaad0,0xdb324u},
    {0xaad4,0xeb704u},
    {0xaad8,0xeb6a4u},
    {0xaadc,0xeb6a8u},
    {0xaae0,0xeb710u},
    {0xaae4,0xeb714u},
    {0xaae8,0xeb720u},
    {0xaaec,0xeb724u},
    {0xaaf0,0xeb728u},
    {0xaaf4,0xeb72cu},
    {0xaaf8,0xeb7a0u},
    {0xaafc,0xeb7a4u},
    {0xab00,0xeb7a8u},
    {0xab04,0xeb7b0u},
    {0xab08,0xeb7b4u},
    {0xab0c,0xeb7b8u},
    {0xab10,0xeb7a5u},
    {0xab14,0xeb7a9u},
    {0xab18,0xeb7adu},
    {0xab1c,0xeb7b1u},
    {0xab20,0xeb7b5u},
    {0xab24,0xeb7b9u},
    {0xab28,0xeb7c5u},
    {0xab2c,0xeb7c9u},
    {0xab30,0xeb7d1u},
    {0xab34,0xeb7d5u},
    {0xab38,0xeb7d9u},
    {0xab3c,0xeb7c6u},
    {0xab40,0xeb7cau},
    {0xab44,0xeb7ceu},
    {0xab48,0xeb7d2u},
    {0xab4c,0xeb7d6u},
    {0xab50,0xeb7c3u},
    {0xab54,0xeb7c7u},
    {0xab58,0xeb7cbu},
    {0xab5c,0xeb7cfu},
    {0xab60,0xeb7d7u},
    {0xab64,0xeb7dbu},
    {0xab68,0xeb7dbu},
    {0xab6c,0xeb7dbu},
    {0xab70,0xeb7dbu},
    {0xab74,0xeb7dbu},
    {0xab78,0xeb7dbu},
    {0xab7c,0xeb7dbu},
    {0xab80,0xeb7dbu},
    {0xab84,0xeb7dbu},
    {0xab88,0xeb7dbu},
    {0xab8c,0xeb7dbu},
    {0xab90,0xeb7dbu},
    {0xab94,0xeb7dbu},
    {0xab98,0xeb7dbu},
    {0xab9c,0xeb7dbu},
    {0xaba0,0xeb7dbu},
    {0xaba4,0xeb7dbu},
    {0xaba8,0xeb7dbu},
    {0xabac,0xeb7dbu},
    {0xabb0,0xeb7dbu},
    {0xabb4,0xeb7dbu},
    {0xabb8,0xeb7dbu},
    {0xabbc,0xeb7dbu},
    {0xabc0,0xeb7dbu},
    {0xabc4,0xeb7dbu},
    {0xabc8,0xeb7dbu},
    {0xabcc,0xeb7dbu},
    {0xabd0,0xeb7dbu},
    {0xabd4,0xeb7dbu},
    {0xabd8,0xeb7dbu},
    {0xabdc,0xeb7dbu},
    {0xabe0,0xeb7dbu},
    {0xabe4,0xeb7dbu},
    {0xabe8,0xeb7dbu},
    {0xabec,0xeb7dbu},
    {0xabf0,0xeb7dbu},
    {0xabf4,0xeb7dbu},
    {0xabf8,0xeb7dbu},
    {0xabfc,0xeb7dbu},
    {0xa204,0x4u},
    {0xa20c,0x1f000u},
    {0xb20c,0x1f000u},
    {0xa21c,0x1883800au},
    {0xa230,0x108u},
    {0xa250,0x4a000u},
    {0xa358,0x7999aa0eu},
};
/*
 * Copyright (c) 2010-2011 Atheros Communications Inc.
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
/* AR9285 1.2 and XE2.0 2 GHz HT20 gain tables from ath9k. */
static const uint32_t tx_gain_0[][2]={
    {0xa300,0x0u},
    {0xa304,0x9200u},
    {0xa308,0x10208u},
    {0xa30c,0x19608u},
    {0xa310,0x22618u},
    {0xa314,0x2a6c9u},
    {0xa318,0x31710u},
    {0xa31c,0x35718u},
    {0xa320,0x38758u},
    {0xa324,0x3c75au},
    {0xa328,0x4075cu},
    {0xa32c,0x4475eu},
    {0xa330,0x4679fu},
    {0xa334,0x487dfu},
    {0xa338,0x3891eu},
    {0xa33c,0x3a95eu},
    {0xa340,0x3e9dfu},
    {0xa344,0x3e9dfu},
    {0xa348,0x3e9dfu},
    {0xa34c,0x3e9dfu},
    {0xa350,0x3e9dfu},
    {0xa354,0x3e9dfu},
    {0x7814,0x924934a8u},
    {0x7828,0x26d2491bu},
    {0x7830,0xedb6d96eu},
    {0x7838,0xfac68801u},
    {0x783c,0x1fffeu},
    {0x7840,0xffeb1a20u},
    {0x786c,0x48609eb4u},
    {0x7820,0xc04u},
    {0xa274,0xa21a652u},
    {0xa278,0x39ce739cu},
    {0xa27c,0x50e039cu},
    {0xa394,0x39ce739cu},
    {0xa398,0x39cu},
    {0xa3dc,0x39ce739cu},
    {0xa3e0,0x39cu},
};
static const uint32_t tx_gain_1[][2]={
    {0xa300,0x0u},
    {0xa304,0x6200u},
    {0xa308,0x8201u},
    {0xa30c,0xb240u},
    {0xa310,0xd241u},
    {0xa314,0xf600u},
    {0xa318,0x12800u},
    {0xa31c,0x16802u},
    {0xa320,0x1b805u},
    {0xa324,0x21a80u},
    {0xa328,0x28b00u},
    {0xa32c,0x2ab40u},
    {0xa330,0x2cd80u},
    {0xa334,0x33d82u},
    {0xa338,0x3891eu},
    {0xa33c,0x3a95eu},
    {0xa340,0x3e9dfu},
    {0xa344,0x3e9dfu},
    {0xa348,0x3e9dfu},
    {0xa34c,0x3e9dfu},
    {0xa350,0x3e9dfu},
    {0xa354,0x3e9dfu},
    {0x7814,0x924934a8u},
    {0x7828,0x26d2491bu},
    {0x7830,0xedb6d96eu},
    {0x7838,0xfac68803u},
    {0x783c,0x1fffeu},
    {0x7840,0xffeb1a20u},
    {0x786c,0x8609ebeu},
    {0x7820,0xc00u},
    {0xa274,0xa216652u},
    {0xa278,0xe739ce7u},
    {0xa27c,0x50380e7u},
    {0xa394,0xe739ce7u},
    {0xa398,0xe7u},
    {0xa3dc,0xe739ce7u},
    {0xa3e0,0xe7u},
};
static const uint32_t tx_gain_2[][2]={
    {0xa300,0x0u},
    {0xa304,0x9200u},
    {0xa308,0x10208u},
    {0xa30c,0x19608u},
    {0xa310,0x22618u},
    {0xa314,0x2a6c9u},
    {0xa318,0x31710u},
    {0xa31c,0x35718u},
    {0xa320,0x38758u},
    {0xa324,0x3c75au},
    {0xa328,0x4075cu},
    {0xa32c,0x4475eu},
    {0xa330,0x4679fu},
    {0xa334,0x487dfu},
    {0xa338,0x3891eu},
    {0xa33c,0x3a95eu},
    {0xa340,0x3e9dfu},
    {0xa344,0x3e9dfu},
    {0xa348,0x3e9dfu},
    {0xa34c,0x3e9dfu},
    {0xa350,0x3e9dfu},
    {0xa354,0x3e9dfu},
    {0x7814,0x92497ca8u},
    {0x7828,0x4ad2491bu},
    {0x7830,0xedb6da6eu},
    {0x7838,0xdac71441u},
    {0x783c,0x2481f6feu},
    {0x7840,0xba5f638cu},
    {0x786c,0x48609eb4u},
    {0x7820,0xc04u},
    {0xa274,0xa21a652u},
    {0xa278,0x39ce739cu},
    {0xa27c,0x50e039cu},
    {0xa394,0x39ce739cu},
    {0xa398,0x39cu},
    {0xa3dc,0x39ce739cu},
    {0xa3e0,0x39cu},
};
static const uint32_t tx_gain_3[][2]={
    {0xa300,0x0u},
    {0xa304,0x6200u},
    {0xa308,0x8201u},
    {0xa30c,0xb240u},
    {0xa310,0xd241u},
    {0xa314,0xf600u},
    {0xa318,0x12800u},
    {0xa31c,0x16802u},
    {0xa320,0x1b805u},
    {0xa324,0x21a80u},
    {0xa328,0x28b00u},
    {0xa32c,0x2ab40u},
    {0xa330,0x2cd80u},
    {0xa334,0x33d82u},
    {0xa338,0x3891eu},
    {0xa33c,0x3a95eu},
    {0xa340,0x3e9dfu},
    {0xa344,0x3e9dfu},
    {0xa348,0x3e9dfu},
    {0xa34c,0x3e9dfu},
    {0xa350,0x3e9dfu},
    {0xa354,0x3e9dfu},
    {0x7814,0x92497ca8u},
    {0x7828,0x4ad2491bu},
    {0x7830,0xedb6da6eu},
    {0x7838,0xdac71443u},
    {0x783c,0x2481f6feu},
    {0x7840,0xba5f638cu},
    {0x786c,0x8609ebeu},
    {0x7820,0xc00u},
    {0xa274,0xa216652u},
    {0xa278,0xe739ce7u},
    {0xa27c,0x50380e7u},
    {0xa394,0xe739ce7u},
    {0xa398,0xe7u},
    {0xa3dc,0xe739ce7u},
    {0xa3e0,0xe7u},
};
static const uint32_t phy_ini_2[][2]={
    {0x9808,0x0u},
    {0x980c,0xafe68e30u},
    {0x9810,0xfd14e000u},
    {0x9814,0x9c0a9f6bu},
    {0x982c,0xa000u},
    {0x983c,0x200400u},
    {0x984c,0x40233cu},
    {0x9854,0x44u},
    {0x9900,0x0u},
    {0x9904,0x0u},
    {0x9908,0x0u},
    {0x990c,0x0u},
    {0x9910,0x1002310u},
    {0x991c,0x10000fffu},
    {0x9920,0x4900000u},
    {0x9928,0x1u},
    {0x992c,0x4u},
    {0x9934,0x1e1f2022u},
    {0x9938,0xa0b0c0du},
    {0x993c,0x0u},
    {0x9940,0x14750604u},
    {0x9948,0x9280c00au},
    {0x994c,0x20028u},
    {0x9954,0x5f3ca3deu},
    {0x9958,0x2108ecffu},
    {0x9968,0x3ceu},
    {0x9970,0x192bb514u},
    {0x9974,0x0u},
    {0x9978,0x1u},
    {0x9980,0x0u},
    {0x9984,0x0u},
    {0x9988,0x0u},
    {0x998c,0x0u},
    {0x9990,0x0u},
    {0x9994,0x0u},
    {0x9998,0x0u},
    {0x999c,0x0u},
    {0x99a0,0x0u},
    {0x99a4,0x1u},
    {0x99a8,0x201fff00u},
    {0x99ac,0x2def0400u},
    {0x99b0,0x3051000u},
    {0x99b4,0x820u},
    {0x99dc,0x0u},
    {0x99e0,0x0u},
    {0x99e4,0xaaaaaaaau},
    {0x99e8,0x3c466478u},
    {0x99ec,0xcc80caau},
    {0x99f0,0x0u},
    {0xa208,0x803e68c8u},
    {0xa210,0x4080a333u},
    {0xa214,0x206c10u},
    {0xa218,0x9c4060u},
    {0xa220,0x1834061u},
    {0xa224,0x400u},
    {0xa228,0x3b5u},
    {0xa22c,0x0u},
    {0xa234,0x20202020u},
    {0xa238,0x20202020u},
    {0xa244,0x0u},
    {0xa248,0xfffffffcu},
    {0xa24c,0x0u},
    {0xa254,0x0u},
    {0xa258,0xccb5380u},
    {0xa25c,0x15151501u},
    {0xa260,0xdfa90f01u},
    {0xa268,0x0u},
    {0xa26c,0xebae9e6u},
    {0xa388,0xc000000u},
    {0xa38c,0x20202020u},
    {0xa390,0x20202020u},
    {0xa39c,0x1u},
    {0xa3a0,0x0u},
    {0xa3a4,0x0u},
    {0xa3a8,0x0u},
    {0xa3ac,0x0u},
    {0xa3b0,0x0u},
    {0xa3b4,0x0u},
    {0xa3b8,0x0u},
    {0xa3bc,0x0u},
    {0xa3c0,0x0u},
    {0xa3c4,0x0u},
    {0xa3cc,0x20202020u},
    {0xa3d0,0x20202020u},
    {0xa3d4,0x20202020u},
    {0xa3e4,0x0u},
    {0xa3e8,0x18c43433u},
    {0xa3ec,0xf70081u},
};
static int apply_phy_rows(const ar9285_reset_io *io,const uint32_t rows[][2],unsigned n){
    for(unsigned i=0;i<n;i++){
        io->write(io->ctx,rows[i][0],rows[i][1]);
        if(rows[i][0]>=0x7800&&rows[i][0]<0x78a0){
            if(!io->delay(io->ctx,100))return 0;
        }else if((i&63u)==63u&&!io->delay(io->ctx,1))return 0;
    }
    return 1;
}
static int program_phy_defaults(const ar9285_reset_io *io){
    if(io->read(io->ctx,0x0840)!=0||(io->read(io->ctx,8)&4u))return 0;
    io->write(io->ctx,0x9800,7);
    io->write(io->ctx,0x9830,0);
    if(!apply_phy_rows(io,phy_ini_0,sizeof(phy_ini_0)/sizeof(phy_ini_0[0])))return 0;
    return apply_phy_rows(io,phy_ini_2,sizeof(phy_ini_2)/sizeof(phy_ini_2[0]));
}
static int rf_bus_acquire(const ar9285_reset_io *io){
    if(io->read(io->ctx,0x997c)!=0)return 0;
    io->write(io->ctx,0x997c,1);
    for(unsigned i=0;i<1000;i++){
        uint32_t grant=io->read(io->ctx,0x9c20);
        if(grant==UINT32_MAX)break;
        if(grant&1u)return 1;
        if(!io->delay(io->ctx,10))break;
    }
    io->write(io->ctx,0x997c,0);
    return 0;
}
static int rf_bus_release(const ar9285_reset_io *io){
    io->write(io->ctx,0x997c,0);
    return io->read(io->ctx,0x997c)==0;
}

/* Common analog defaults from ath9k ar9285Common_9285_1_2.
 * Preserve the silicon identification bits in SYNTH9. */
static const uint32_t analog_ini[][2]={
    {0x7800,0x140000u},
    {0x7804,0xe4548d8u},
    {0x7808,0x54214514u},
    {0x780c,0x2025830u},
    {0x7810,0x71c0d388u},
    {0x781c,0x0u},
    {0x7824,0xd86fffu},
    {0x782c,0x6e36d97bu},
    {0x7834,0x71400087u},
    {0x7844,0xc0db6u},
    {0x7848,0x6db6246fu},
    {0x784c,0x6d9b66dbu},
    {0x7850,0x6d8c6dbau},
    {0x7854,0x40000u},
    {0x7858,0xdb003012u},
    {0x785c,0x4924914u},
    {0x7860,0x21084210u},
    {0x7864,0xf7d7ffdeu},
    {0x7868,0xc2034080u},
    {0x7870,0x10142c00u},
};
static int program_analog_defaults(const ar9285_reset_io *io,uint32_t chip){
    for(unsigned i=0;i<sizeof(analog_ini)/sizeof(analog_ini[0]);i++){
        unsigned reg=analog_ini[i][0];uint32_t value=analog_ini[i][1];
        if(reg==0x7868)value=(value&~7u)|(chip&7u);
        io->write(io->ctx,reg,value);
        if(!io->delay(io->ctx,100))return 0;
        if(io->read(io->ctx,reg)==UINT32_MAX)return 0;
    }
    return 1;
}

/* Select the physical gain variant, not a user-selected power boost.
 * Called under RF bus ownership after the platform baseline is set. */
static int program_tx_gain(const ar9285_reset_io *io,unsigned high_power,unsigned xe){
    const uint32_t (*rows)[2]=xe?(high_power?tx_gain_3:tx_gain_2):
        (high_power?tx_gain_1:tx_gain_0);
    return apply_phy_rows(io,rows,37);
}

/* AR9285 4K EEPROM modal baseband configuration (20 MHz).
 * Layout/register reference: Linux ath9k eeprom.h, eeprom_4k.c,
 * ar9002_phy.h. Includes modal analog bias and fractional synthesizer.
 * Apply only after the platform's initial PHY register table. */
static uint32_t modal_le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|
        ((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
/* AR9285 2.4 GHz fractional synthesizer and 4K modal analog bias.
 * Register definitions: ath9k reg.h, ar9002_phy.h. The platform must
 * establish the initial PHY table and analog bus access first. */
static int program_rf(const ar9285_reset_io *io,const uint8_t *m,unsigned ch){
    if(ch<1||ch>13)return 0;
    unsigned ob[5],d1[5],d2[5],v=m[37];
    ob[0]=m[25]&15;d1[0]=m[26]&15;d2[0]=v?m[36]&15:d1[0];
    for(unsigned i=1;i<5;i++){
        ob[i]=v?m[25]>>4:ob[0];
        d1[i]=v?m[26]>>4:d1[0];
        d2[i]=v?m[36]>>4:d2[0];
    }
    if(v>=2){
        ob[2]=m[38]&15;ob[3]=m[38]>>4;ob[4]=m[39]&15;
        d1[2]=m[40]&15;d1[3]=m[40]>>4;d1[4]=m[41]&15;
        d2[2]=m[42]&15;d2[3]=m[42]>>4;d2[4]=m[43]&15;
    }
    uint32_t a=0,b=0;
    for(unsigned i=0;i<5;i++){
        if(ob[i]>7||d1[i]>7||d2[i]>7)return 0;
        a|=(uint32_t)ob[i]<<(21-3*i);
        b|=(uint32_t)d2[i]<<(23-3*i);
    }
    for(unsigned i=0;i<3;i++)a|=(uint32_t)d1[i]<<(6-3*i);
    b|=(uint32_t)d1[3]<<29;b|=(uint32_t)d1[4]<<26;
    uint32_t r3=io->read(io->ctx,0x7828),r4=io->read(io->ctx,0x782c);
    uint32_t synth=io->read(io->ctx,0x9874),cck=io->read(io->ctx,0xa204);
    if(r3==UINT32_MAX||r4==UINT32_MAX||synth==UINT32_MAX||cck==UINT32_MAX)return 0;
    r3=(r3&~0x00ffffffu)|a;r4=(r4&~0xfffff800u)|b;
    io->write(io->ctx,0x7828,r3);
    if(!io->delay(io->ctx,100)||io->read(io->ctx,0x7828)!=r3)return 0;
    io->write(io->ctx,0x782c,r4);
    if(!io->delay(io->ctx,100)||io->read(io->ctx,0x782c)!=r4)return 0;
    /* 40 MHz reference, 30 MHz effective reference, 17 fractional bits. */
    unsigned mhz=2407+5*ch;
    synth=(synth&0xc0000000u)|0x30000000u|((mhz<<17)/30u);
    cck&=~0x10u;
    io->write(io->ctx,0xa204,cck);
    io->write(io->ctx,0x9874,synth);
    return io->delay(io->ctx,1000)&&io->read(io->ctx,0xa204)==cck&&
        io->read(io->ctx,0x9874)==synth;
}
static int program_board_baseband(const ar9285_init_config *c,const ar9285_info *b){
    const ar9285_reset_io *io=&c->transport->engine->io;
    uint8_t raw[376];uint16_t w,checksum=0;
    if(b->revision!=2||!c->eeprom(c->eeprom_ctx,0,&w)||w!=0xa55a)return 0;
    for(unsigned i=0;i<188;i++){
        if(!c->eeprom(c->eeprom_ctx,64+i,&w))return 0;
        checksum^=w;raw[2*i]=(uint8_t)w;raw[2*i+1]=(uint8_t)(w>>8);
    }
    if(checksum!=0xffff||raw[0]!=120||raw[1]!=1||
       (raw[4]|((unsigned)raw[5]<<8))!=b->version||
       raw[18]!=1||raw[19]!=1)return 0;
    for(unsigned i=0;i<6;i++)if(raw[12+i]!=b->mac[i])return 0;
    if(raw[31]>1||raw[31]!=c->high_power)return 0;
    const uint8_t *m=raw+52;
    unsigned minor=b->version&0xfff;
    unsigned atten=minor>=3?m[10]:23;
    if(m[9]>127||atten>127||m[11]>127||
       (minor>=3&&(m[31]>63||m[32]>31||m[34]>63||m[35]>31)))return 0;
    uint32_t gain=(atten<<7)|((uint32_t)m[11]<<14);
    uint32_t extra=(uint32_t)m[31]|((uint32_t)m[32]<<12)|
        ((uint32_t)m[34]<<6)|((uint32_t)m[35]<<17);
    struct setting {unsigned reg;uint32_t mask,value;} settings[]={
        {0x9964,UINT32_MAX,modal_le32(m+4)},
        {0x9960,0,modal_le32(m)},
        {0x9920,0x7ffu,((uint32_t)(m[22]&63)<<5)|(m[23]&31)},
        {0x9848,0x001fff80u,gain},{0xa848,0x001fff80u,gain},
        {0xa20c,0x003fffffu,extra},{0xb20c,0x003fffffu,extra},
        {0x9844,0x3f80u,(uint32_t)m[9]<<7},
        {0x9850,0xffu,m[12]},
        {0x9828,0xff0000u,(uint32_t)m[16]<<16},
        {0x9834,UINT32_MAX,((uint32_t)m[15]*0x01010000u)|((uint32_t)m[17]*0x101u)},
        {0x9864,0xff000u,(uint32_t)m[18]<<12},
        {0x99b8,0xffu,m[18]},
        {0x9824,0xffffu,(uint32_t)m[28]|((uint32_t)m[29]<<8)}
    };
    uint32_t values[sizeof(settings)/sizeof(settings[0])];
    if(io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u)||(io->read(io->ctx,0x7044)&15u)!=2)return 0;
    for(unsigned i=0;i<sizeof(settings)/sizeof(settings[0]);i++){
        if(minor<3&&(i==5||i==6))continue;
        uint32_t old=io->read(io->ctx,settings[i].reg);
        if(old==UINT32_MAX)return 0;
        values[i]=(old&~settings[i].mask)|settings[i].value;
    }
    for(unsigned i=0;i<sizeof(settings)/sizeof(settings[0]);i++){
        if(minor<3&&(i==5||i==6))continue;
        io->write(io->ctx,settings[i].reg,values[i]);
        if(io->read(io->ctx,settings[i].reg)!=values[i])return 0;
    }
    if(!rf_bus_acquire(io))return 0;
    uint32_t chip=io->read(io->ctx,0x7868);
    int ok=chip!=UINT32_MAX&&program_tx_gain(io,c->high_power,(chip&7u)==1u)&&
        program_analog_defaults(io,chip)&&program_rf(io,m,c->transport->channel);
    int released=rf_bus_release(io);
    return ok&&released;
}
/* Initialize all ten legacy QCU/DCU register banks while DMA is stopped.
 * Only the selected polling queue is mapped; other queues stay unmapped.
 * Reference: ath9k reg.h and mac.c, legacy station data queue defaults. */
static int program_mac_queues(const ar9285_transport *t){
    const ar9285_reset_io *io=&t->engine->io;
    if(t->queue>=10||t->tries<1||t->tries>15||
       t->engine->state!=AR9285_DMA_OFF||io->read(io->ctx,0x0840)!=0)return 0;
    uint32_t cr=io->read(io->ctx,8);
    if(cr==UINT32_MAX||(cr&4u))return 0;
    for(unsigned q=0;q<10;q++){
        uint32_t pending=io->read(io->ctx,0x0a00+4*q);
        if(pending==UINT32_MAX||(pending&3u))return 0;
    }
    unsigned cwmin=(t->rate==0x1b||t->rate==0x1a||t->rate==0x19||
        t->rate==0x18||t->rate==0x1e||t->rate==0x1d||t->rate==0x1c)?31:15;
    struct queue_setting {unsigned base;uint32_t value,mask;} settings[]={
        {0x0800,0,UINT32_MAX}, /* descriptor pointer */
        {0x08c0,0,UINT32_MAX}, /* no CBR scheduling */
        {0x0900,0,0x01ffffffu}, /* no timed gating */
        {0x09c0,0x800,0xfffu}, /* ASAP, early termination */
        {0x1040,cwmin|(1023u<<10)|(2u<<20),0x0fffffffu},
        {0x1080,t->tries|(32u<<8)|(32u<<14),0x000fff0fu},
        {0x10c0,0,0x001fffffu}, /* no TXOP burst */
        {0x1100,0x1102,0x00ffffffu} /* contention/backoff */
    };
    /* Disconnect every DCU before reprogramming queues. */
    for(unsigned q=0;q<10;q++){
        unsigned reg=0x1000+4*q;
        io->write(io->ctx,reg,0);
        if(io->read(io->ctx,reg)!=0)return 0;
    }
    for(unsigned q=0;q<10;q++){
        for(unsigned i=0;i<sizeof(settings)/sizeof(settings[0]);i++){
            unsigned reg=settings[i].base+4*q;
            io->write(io->ctx,reg,settings[i].value);
            uint32_t got=io->read(io->ctx,reg);
            if(got==UINT32_MAX||(got&settings[i].mask)!=settings[i].value)return 0;
        }
    }
    /* Polling mode: leave queue interrupts disabled. */
    for(unsigned reg=0x00a4;reg<=0x00ac;reg+=4){
        io->write(io->ctx,reg,0);
        if(io->read(io->ctx,reg)!=0)return 0;
    }
    unsigned reg=0x1000+4*t->queue;
    uint32_t mask=1u<<t->queue;
    io->write(io->ctx,reg,mask);
    return io->read(io->ctx,reg)==mask;
}

/* Intersect authenticated local rules with existing platform restrictions. */
static int verified_policy(const ar9285_init_config *c,ar9285_power_policy *p){
    if(!c||!c->policy||c->indoor>1)return 0;
    *p=*c->policy;
    if(!ar9285_reg_apply_verified(p,c->country,(int)c->indoor))return 0;
    p->local_channels &= c->policy->local_channels;
    p->passive_channels |= c->policy->passive_channels;
    for(unsigned i=0;i<13;i++)if(c->policy->local_eirp[i]<p->local_eirp[i])
        p->local_eirp[i]=c->policy->local_eirp[i];
    return p->local_channels!=0;
}
/* Serialized, explicit initialization entry point. Never start DMA before
 * authenticated policy, board setup, calibration and RF verification. */
int ar9285_initialize(const ar9285_init_config *c,ar9285_init_result *s,wifi_transport *out){
    if(!s||!out)return 0;
    s->state=AR9285_INIT_OFF;s->failed_stage=0;s->noise_dbm=0;s->pa_offset=0;
    *out=(wifi_transport){0};
    if(!c||!c->transport||!c->transport->engine||!c->eeprom||!c->policy||
       !c->board_setup||!c->verify||c->high_power>1)return 0;
    ar9285_transport *t=c->transport;ar9285_engine *e=t->engine;
    const ar9285_reset_io *io=&e->io;
    if(t->active||e->state!=AR9285_DMA_OFF||!io->read||!io->write||!io->delay||!e->bus_master||
       t->channel<1||t->channel>13||(c->ht&&c->ht->secondary))return 0;
    ar9285_info b;ar9285_tables tables;ar9285_pdadc pd;
    ar9285_ctl_table ctl;ar9285_rate_power legacy;ar9285_ht_power ht;
    unsigned group=c->ctl_group?c->ctl_group:0xe0;
    unsigned rev;int limit;
    ar9285_power_policy authenticated;
    if(!verified_policy(c,&authenticated))goto error;
    if(!ar9285_revision(io->read(io->ctx,0x4020),&rev)||rev!=2||
       !ar9285_eeprom_read_info(c->eeprom,c->eeprom_ctx,&b))goto error;
    b.revision=rev;
    if(b.rf_silent&1u)goto error; /* no GPIO RF-kill implementation */
    if(!ar9285_read_tables(c->eeprom,c->eeprom_ctx,&tables)||
       !ar9285_power_limit(&b,&authenticated,t->channel,c->requested,&limit)||
       !ar9285_eeprom_read_ctl(c->eeprom,c->eeprom_ctx,&ctl)||
       !ar9285_calculate_rate_power(&tables,&ctl,&b,&authenticated,group,
           t->channel,0,limit,0,&legacy,&ht)||
       !ar9285_generate_pdadc(&tables,t->channel,&pd))goto error;
    s->state=AR9285_INIT_VALIDATED;
    if(io->read(io->ctx,0x0840)!=0||
       (io->read(io->ctx,8)&4u)||!e->bus_master(io->ctx,0))goto error;
    if(!ar9285_reset_sequence(io,AR9285_RESET_WARM))goto error;
    s->state=AR9285_INIT_RESET;
    if(!program_phy_defaults(io)||
       !c->board_setup(c->platform,&b,&tables,t->channel)||
       !program_board_baseband(c,&b)||!program_station_mac(io,&b))goto error;
    s->state=AR9285_INIT_BOARD;
    if(!ar9285_cl_calibrate(io,rev,c->ht!=0)||
       !ar9285_pa_calibrate(io,rev,c->high_power,&s->pa_offset)||
       !ar9285_iq_calibrate(io)||!ar9285_noise_measure(io,&s->noise_dbm))goto error;
    s->state=AR9285_INIT_CALIBRATED;
    if(!ar9285_program_pdadc(io,&pd)||
       !ar9285_program_legacy_power(io,&b,&authenticated,&legacy,limit)||
       (c->ht&&!ar9285_program_ht_power(io,&b,&authenticated,&ht,limit,limit)))goto error;
    s->state=AR9285_INIT_POWER;
    /* RF quality and board-dependent power mapping must be verified before
     * the MAC can emit automatic acknowledgements or data frames. */
    if(!program_mac_queues(t)||!c->verify(c->platform,t->channel,limit))goto error;
    if(!ar9285_transport_start(t,out))goto error;
    s->state=AR9285_INIT_READY;
    return 1;
error:
    s->failed_stage=s->state;s->state=AR9285_INIT_ERROR;
    if(e->state!=AR9285_DMA_OFF)(void)ar9285_transport_stop(t);
    if(!e->bus_master(io->ctx,0))e->state=AR9285_DMA_FAULT;
    return 0;
}

int ar9285_switch_channel(const ar9285_init_config *c,unsigned channel,
    ar9285_init_result *s,wifi_transport *out){
    if(!c||!s||!out||!c->transport||!c->transport->engine||!c->policy||
       !c->eeprom||!c->board_setup||!c->verify||
       channel<1||channel>13||(c->ht&&c->ht->secondary))return 0;
    ar9285_transport *t=c->transport;
    ar9285_engine *e=t->engine;
    if(!e->io.read||!e->io.write||!e->io.delay||!e->bus_master||
       e->state==AR9285_DMA_FAULT||c->high_power>1)return 0;
    /* Reject forbidden channels before touching the active radio. The EEPROM
     * identity is checked again by initialize after stopping DMA. */
    ar9285_power_policy authenticated;
    if(!verified_policy(c,&authenticated))return 0;
    unsigned bit=1u<<(channel-1);
    if(!(authenticated.board_channels&authenticated.local_channels&bit)||
       (authenticated.passive_channels&bit))return 0;
    *out=(wifi_transport){0};
    s->state=AR9285_INIT_OFF;s->failed_stage=0;s->noise_dbm=0;s->pa_offset=0;
    if(!ar9285_transport_stop(t)){
        s->state=AR9285_INIT_ERROR;return 0;
    }
    t->channel=channel;
    if(!ar9285_initialize(c,s,out)){
        t->active=0;t->channel=0;
        *out=(wifi_transport){0};
        return 0;
    }
    return 1;
}
