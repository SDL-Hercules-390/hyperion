/* PFPO.C       (c) Copyright Roger Bowler, 2009-2012                */
/*              Perform Floating Point Operation instruction         */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

/*              (c) Copyright Bernard van der Helm, 2009-2011        */
/*              Noordwijkerhout, The Netherlands                     */

/*              (C) Copyright Bob Wood, 2018-2021                    */

/*-------------------------------------------------------------------*/
/* This module implements the Perform Floating Point Operation       */
/* instruction described in the manual SA22-7832-12.                 */
/*                                                                   */
/* The conversions are exact until the one and only rounding: the    */
/* source is decoded to an integer times a power of its radix, the   */
/* quotient of two big integers gives some more digits than the      */
/* target can hold, and the digits that do not fit are dropped one   */
/* by one, with a note of what was lost.                             */
/*-------------------------------------------------------------------*/

#include "hstdinc.h"

#define _HENGINE_DLL_
#define _PFPO_C_

#include "hercules.h"
#include "opcode.h"

#if defined( FEATURE_044_PFPO_FACILITY )

#if !defined( _PFPO_ARCH_INDEPENDENT_ )
#define       _PFPO_ARCH_INDEPENDENT_

#define GR0_IS( _optbits )    ((_optbits) & 0x80)   /* Inexact supp. */
#define GR0_AE( _optbits )    ((_optbits) & 0x40)   /* Alt. action   */
#define GR0_58( _optbits )    ((_optbits) & 0x20)   /* HFP overflow / DQPC  */
#define GR0_59( _optbits )    ((_optbits) & 0x10)   /* HFP underflow / DPQC */
#define GR0_RM( _optbits )    ((_optbits) & 0x0F)

const uint16_t DPD2BIN[1024]={    0,    1,    2,    3,    4,    5,    6,    7,
    8,    9,   80,   81,  800,  801,  880,  881,   10,   11,   12,   13,   14,
   15,   16,   17,   18,   19,   90,   91,  810,  811,  890,  891,   20,   21,
   22,   23,   24,   25,   26,   27,   28,   29,   82,   83,  820,  821,  808,
  809,   30,   31,   32,   33,   34,   35,   36,   37,   38,   39,   92,   93,
  830,  831,  818,  819,   40,   41,   42,   43,   44,   45,   46,   47,   48,
   49,   84,   85,  840,  841,   88,   89,   50,   51,   52,   53,   54,   55,
   56,   57,   58,   59,   94,   95,  850,  851,   98,   99,   60,   61,   62,
   63,   64,   65,   66,   67,   68,   69,   86,   87,  860,  861,  888,  889,
   70,   71,   72,   73,   74,   75,   76,   77,   78,   79,   96,   97,  870,
  871,  898,  899,  100,  101,  102,  103,  104,  105,  106,  107,  108,  109,
  180,  181,  900,  901,  980,  981,  110,  111,  112,  113,  114,  115,  116,
  117,  118,  119,  190,  191,  910,  911,  990,  991,  120,  121,  122,  123,
  124,  125,  126,  127,  128,  129,  182,  183,  920,  921,  908,  909,  130,
  131,  132,  133,  134,  135,  136,  137,  138,  139,  192,  193,  930,  931,
  918,  919,  140,  141,  142,  143,  144,  145,  146,  147,  148,  149,  184,
  185,  940,  941,  188,  189,  150,  151,  152,  153,  154,  155,  156,  157,
  158,  159,  194,  195,  950,  951,  198,  199,  160,  161,  162,  163,  164,
  165,  166,  167,  168,  169,  186,  187,  960,  961,  988,  989,  170,  171,
  172,  173,  174,  175,  176,  177,  178,  179,  196,  197,  970,  971,  998,
  999,  200,  201,  202,  203,  204,  205,  206,  207,  208,  209,  280,  281,
  802,  803,  882,  883,  210,  211,  212,  213,  214,  215,  216,  217,  218,
  219,  290,  291,  812,  813,  892,  893,  220,  221,  222,  223,  224,  225,
  226,  227,  228,  229,  282,  283,  822,  823,  828,  829,  230,  231,  232,
  233,  234,  235,  236,  237,  238,  239,  292,  293,  832,  833,  838,  839,
  240,  241,  242,  243,  244,  245,  246,  247,  248,  249,  284,  285,  842,
  843,  288,  289,  250,  251,  252,  253,  254,  255,  256,  257,  258,  259,
  294,  295,  852,  853,  298,  299,  260,  261,  262,  263,  264,  265,  266,
  267,  268,  269,  286,  287,  862,  863,  888,  889,  270,  271,  272,  273,
  274,  275,  276,  277,  278,  279,  296,  297,  872,  873,  898,  899,  300,
  301,  302,  303,  304,  305,  306,  307,  308,  309,  380,  381,  902,  903,
  982,  983,  310,  311,  312,  313,  314,  315,  316,  317,  318,  319,  390,
  391,  912,  913,  992,  993,  320,  321,  322,  323,  324,  325,  326,  327,
  328,  329,  382,  383,  922,  923,  928,  929,  330,  331,  332,  333,  334,
  335,  336,  337,  338,  339,  392,  393,  932,  933,  938,  939,  340,  341,
  342,  343,  344,  345,  346,  347,  348,  349,  384,  385,  942,  943,  388,
  389,  350,  351,  352,  353,  354,  355,  356,  357,  358,  359,  394,  395,
  952,  953,  398,  399,  360,  361,  362,  363,  364,  365,  366,  367,  368,
  369,  386,  387,  962,  963,  988,  989,  370,  371,  372,  373,  374,  375,
  376,  377,  378,  379,  396,  397,  972,  973,  998,  999,  400,  401,  402,
  403,  404,  405,  406,  407,  408,  409,  480,  481,  804,  805,  884,  885,
  410,  411,  412,  413,  414,  415,  416,  417,  418,  419,  490,  491,  814,
  815,  894,  895,  420,  421,  422,  423,  424,  425,  426,  427,  428,  429,
  482,  483,  824,  825,  848,  849,  430,  431,  432,  433,  434,  435,  436,
  437,  438,  439,  492,  493,  834,  835,  858,  859,  440,  441,  442,  443,
  444,  445,  446,  447,  448,  449,  484,  485,  844,  845,  488,  489,  450,
  451,  452,  453,  454,  455,  456,  457,  458,  459,  494,  495,  854,  855,
  498,  499,  460,  461,  462,  463,  464,  465,  466,  467,  468,  469,  486,
  487,  864,  865,  888,  889,  470,  471,  472,  473,  474,  475,  476,  477,
  478,  479,  496,  497,  874,  875,  898,  899,  500,  501,  502,  503,  504,
  505,  506,  507,  508,  509,  580,  581,  904,  905,  984,  985,  510,  511,
  512,  513,  514,  515,  516,  517,  518,  519,  590,  591,  914,  915,  994,
  995,  520,  521,  522,  523,  524,  525,  526,  527,  528,  529,  582,  583,
  924,  925,  948,  949,  530,  531,  532,  533,  534,  535,  536,  537,  538,
  539,  592,  593,  934,  935,  958,  959,  540,  541,  542,  543,  544,  545,
  546,  547,  548,  549,  584,  585,  944,  945,  588,  589,  550,  551,  552,
  553,  554,  555,  556,  557,  558,  559,  594,  595,  954,  955,  598,  599,
  560,  561,  562,  563,  564,  565,  566,  567,  568,  569,  586,  587,  964,
  965,  988,  989,  570,  571,  572,  573,  574,  575,  576,  577,  578,  579,
  596,  597,  974,  975,  998,  999,  600,  601,  602,  603,  604,  605,  606,
  607,  608,  609,  680,  681,  806,  807,  886,  887,  610,  611,  612,  613,
  614,  615,  616,  617,  618,  619,  690,  691,  816,  817,  896,  897,  620,
  621,  622,  623,  624,  625,  626,  627,  628,  629,  682,  683,  826,  827,
  868,  869,  630,  631,  632,  633,  634,  635,  636,  637,  638,  639,  692,
  693,  836,  837,  878,  879,  640,  641,  642,  643,  644,  645,  646,  647,
  648,  649,  684,  685,  846,  847,  688,  689,  650,  651,  652,  653,  654,
  655,  656,  657,  658,  659,  694,  695,  856,  857,  698,  699,  660,  661,
  662,  663,  664,  665,  666,  667,  668,  669,  686,  687,  866,  867,  888,
  889,  670,  671,  672,  673,  674,  675,  676,  677,  678,  679,  696,  697,
  876,  877,  898,  899,  700,  701,  702,  703,  704,  705,  706,  707,  708,
  709,  780,  781,  906,  907,  986,  987,  710,  711,  712,  713,  714,  715,
  716,  717,  718,  719,  790,  791,  916,  917,  996,  997,  720,  721,  722,
  723,  724,  725,  726,  727,  728,  729,  782,  783,  926,  927,  968,  969,
  730,  731,  732,  733,  734,  735,  736,  737,  738,  739,  792,  793,  936,
  937,  978,  979,  740,  741,  742,  743,  744,  745,  746,  747,  748,  749,
  784,  785,  946,  947,  788,  789,  750,  751,  752,  753,  754,  755,  756,
  757,  758,  759,  794,  795,  956,  957,  798,  799,  760,  761,  762,  763,
  764,  765,  766,  767,  768,  769,  786,  787,  966,  967,  988,  989,  770,
  771,  772,  773,  774,  775,  776,  777,  778,  779,  796,  797,  976,  977,
  998,  999};

const uint16_t BIN2DPD[1000]={
     0,    1,    2,    3,    4,    5,    6,    7,    8,    9,
    16,   17,   18,   19,   20,   21,   22,   23,   24,   25,
    32,   33,   34,   35,   36,   37,   38,   39,   40,   41,
    48,   49,   50,   51,   52,   53,   54,   55,   56,   57,
    64,   65,   66,   67,   68,   69,   70,   71,   72,   73,
    80,   81,   82,   83,   84,   85,   86,   87,   88,   89,
    96,   97,   98,   99,  100,  101,  102,  103,  104,  105,
   112,  113,  114,  115,  116,  117,  118,  119,  120,  121,
    10,   11,   42,   43,   74,   75,  106,  107,   78,   79,
    26,   27,   58,   59,   90,   91,  122,  123,   94,   95,
   128,  129,  130,  131,  132,  133,  134,  135,  136,  137,
   144,  145,  146,  147,  148,  149,  150,  151,  152,  153,
   160,  161,  162,  163,  164,  165,  166,  167,  168,  169,
   176,  177,  178,  179,  180,  181,  182,  183,  184,  185,
   192,  193,  194,  195,  196,  197,  198,  199,  200,  201,
   208,  209,  210,  211,  212,  213,  214,  215,  216,  217,
   224,  225,  226,  227,  228,  229,  230,  231,  232,  233,
   240,  241,  242,  243,  244,  245,  246,  247,  248,  249,
   138,  139,  170,  171,  202,  203,  234,  235,  206,  207,
   154,  155,  186,  187,  218,  219,  250,  251,  222,  223,
   256,  257,  258,  259,  260,  261,  262,  263,  264,  265,
   272,  273,  274,  275,  276,  277,  278,  279,  280,  281,
   288,  289,  290,  291,  292,  293,  294,  295,  296,  297,
   304,  305,  306,  307,  308,  309,  310,  311,  312,  313,
   320,  321,  322,  323,  324,  325,  326,  327,  328,  329,
   336,  337,  338,  339,  340,  341,  342,  343,  344,  345,
   352,  353,  354,  355,  356,  357,  358,  359,  360,  361,
   368,  369,  370,  371,  372,  373,  374,  375,  376,  377,
   266,  267,  298,  299,  330,  331,  362,  363,  334,  335,
   282,  283,  314,  315,  346,  347,  378,  379,  350,  351,
   384,  385,  386,  387,  388,  389,  390,  391,  392,  393,
   400,  401,  402,  403,  404,  405,  406,  407,  408,  409,
   416,  417,  418,  419,  420,  421,  422,  423,  424,  425,
   432,  433,  434,  435,  436,  437,  438,  439,  440,  441,
   448,  449,  450,  451,  452,  453,  454,  455,  456,  457,
   464,  465,  466,  467,  468,  469,  470,  471,  472,  473,
   480,  481,  482,  483,  484,  485,  486,  487,  488,  489,
   496,  497,  498,  499,  500,  501,  502,  503,  504,  505,
   394,  395,  426,  427,  458,  459,  490,  491,  462,  463,
   410,  411,  442,  443,  474,  475,  506,  507,  478,  479,
   512,  513,  514,  515,  516,  517,  518,  519,  520,  521,
   528,  529,  530,  531,  532,  533,  534,  535,  536,  537,
   544,  545,  546,  547,  548,  549,  550,  551,  552,  553,
   560,  561,  562,  563,  564,  565,  566,  567,  568,  569,
   576,  577,  578,  579,  580,  581,  582,  583,  584,  585,
   592,  593,  594,  595,  596,  597,  598,  599,  600,  601,
   608,  609,  610,  611,  612,  613,  614,  615,  616,  617,
   624,  625,  626,  627,  628,  629,  630,  631,  632,  633,
   522,  523,  554,  555,  586,  587,  618,  619,  590,  591,
   538,  539,  570,  571,  602,  603,  634,  635,  606,  607,
   640,  641,  642,  643,  644,  645,  646,  647,  648,  649,
   656,  657,  658,  659,  660,  661,  662,  663,  664,  665,
   672,  673,  674,  675,  676,  677,  678,  679,  680,  681,
   688,  689,  690,  691,  692,  693,  694,  695,  696,  697,
   704,  705,  706,  707,  708,  709,  710,  711,  712,  713,
   720,  721,  722,  723,  724,  725,  726,  727,  728,  729,
   736,  737,  738,  739,  740,  741,  742,  743,  744,  745,
   752,  753,  754,  755,  756,  757,  758,  759,  760,  761,
   650,  651,  682,  683,  714,  715,  746,  747,  718,  719,
   666,  667,  698,  699,  730,  731,  762,  763,  734,  735,
   768,  769,  770,  771,  772,  773,  774,  775,  776,  777,
   784,  785,  786,  787,  788,  789,  790,  791,  792,  793,
   800,  801,  802,  803,  804,  805,  806,  807,  808,  809,
   816,  817,  818,  819,  820,  821,  822,  823,  824,  825,
   832,  833,  834,  835,  836,  837,  838,  839,  840,  841,
   848,  849,  850,  851,  852,  853,  854,  855,  856,  857,
   864,  865,  866,  867,  868,  869,  870,  871,  872,  873,
   880,  881,  882,  883,  884,  885,  886,  887,  888,  889,
   778,  779,  810,  811,  842,  843,  874,  875,  846,  847,
   794,  795,  826,  827,  858,  859,  890,  891,  862,  863,
   896,  897,  898,  899,  900,  901,  902,  903,  904,  905,
   912,  913,  914,  915,  916,  917,  918,  919,  920,  921,
   928,  929,  930,  931,  932,  933,  934,  935,  936,  937,
   944,  945,  946,  947,  948,  949,  950,  951,  952,  953,
   960,  961,  962,  963,  964,  965,  966,  967,  968,  969,
   976,  977,  978,  979,  980,  981,  982,  983,  984,  985,
   992,  993,  994,  995,  996,  997,  998,  999, 1000, 1001,
  1008, 1009, 1010, 1011, 1012, 1013, 1014, 1015, 1016, 1017,
   906,  907,  938,  939,  970,  971, 1002, 1003,  974,  975,
   922,  923,  954,  955,  986,  987, 1018, 1019,  990,  991,
    12,   13,  268,  269,  524,  525,  780,  781,   46,   47,
    28,   29,  284,  285,  540,  541,  796,  797,   62,   63,
    44,   45,  300,  301,  556,  557,  812,  813,  302,  303,
    60,   61,  316,  317,  572,  573,  828,  829,  318,  319,
    76,   77,  332,  333,  588,  589,  844,  845,  558,  559,
    92,   93,  348,  349,  604,  605,  860,  861,  574,  575,
   108,  109,  364,  365,  620,  621,  876,  877,  814,  815,
   124,  125,  380,  381,  636,  637,  892,  893,  830,  831,
    14,   15,  270,  271,  526,  527,  782,  783,  110,  111,
    30,   31,  286,  287,  542,  543,  798,  799,  126,  127,
   140,  141,  396,  397,  652,  653,  908,  909,  174,  175,
   156,  157,  412,  413,  668,  669,  924,  925,  190,  191,
   172,  173,  428,  429,  684,  685,  940,  941,  430,  431,
   188,  189,  444,  445,  700,  701,  956,  957,  446,  447,
   204,  205,  460,  461,  716,  717,  972,  973,  686,  687,
   220,  221,  476,  477,  732,  733,  988,  989,  702,  703,
   236,  237,  492,  493,  748,  749, 1004, 1005,  942,  943,
   252,  253,  508,  509,  764,  765, 1020, 1021,  958,  959,
   142,  143,  398,  399,  654,  655,  910,  911,  238,  239,
   158,  159,  414,  415,  670,  671,  926,  927,  254,  255};

/*-------------------------------------------------------------------*/
/* Floating-point formats, by PFPO operand-format code. The value of */
/* a number is an integer of up to 'digits' digits times radix**exp, */
/* with exp from 'emin' to 'emax'.                                   */
/*-------------------------------------------------------------------*/
typedef struct PFPOFMT
{
    int  radix;             /* 2, 10 or 16; zero = invalid format    */
    int  digits;            /* Precision in digits of the radix      */
    int  width;             /* Width of the format in bits           */
    int  fbits;             /* Width of the (trailing) fraction      */
    int  emin, emax;        /* Exponent range                        */
}
PFPOFMT;

static const PFPOFMT pfpofmt[16] =
{
    { 16,   6,  32,  24,    -70,    57 },       /* 00 HFP short      */
    { 16,  14,  64,  56,    -78,    49 },       /* 01 HFP long       */
    { 16,  28, 128, 112,    -92,    35 },       /* 02 HFP extended   */
    {  0 }, { 0 },
    {  2,  24,  32,  23,   -149,   104 },       /* 05 BFP short      */
    {  2,  53,  64,  52,  -1074,   971 },       /* 06 BFP long       */
    {  2, 113, 128, 112, -16494, 16271 },       /* 07 BFP extended   */
    { 10,   7,  32,  20,   -101,    90 },       /* 08 DFP short      */
    { 10,  16,  64,  50,   -398,   369 },       /* 09 DFP long       */
    { 10,  34, 128, 110,  -6176,  6111 },       /* 0A DFP extended   */
};

#define PFPO_FORMAT( _ofc )     (&pfpofmt[ (_ofc) < 16 ? (_ofc) : 15 ])

/*-------------------------------------------------------------------*/
/* Unsigned integers of 128 bits                                     */
/*-------------------------------------------------------------------*/
typedef struct PFPONUM { U64 h, l; } PFPONUM;

static inline PFPONUM num_shl( PFPONUM a, int n )
{
    if (n >= 64) { a.h = a.l << (n - 64);                    a.l = 0;   }
    else if (n)  { a.h = (a.h << n) | (a.l >> (64 - n));     a.l <<= n; }
    return a;
}

static inline PFPONUM num_shr( PFPONUM a, int n )
{
    if (n >= 64) { a.l = a.h >> (n - 64);                    a.h = 0;   }
    else if (n)  { a.l = (a.l >> n) | (a.h << (64 - n));     a.h >>= n; }
    return a;
}

/* The rightmost n bits, n < 128 */
static inline PFPONUM num_low( PFPONUM a, int n )
{
    if (n >= 64) a.h &= ((U64)1 << (n - 64)) - 1;
    else       { a.h  = 0; a.l &= ((U64)1 << n) - 1; }
    return a;
}

static inline PFPONUM num_or( PFPONUM a, PFPONUM b )
{
    a.h |= b.h; a.l |= b.l;
    return a;
}

static inline bool num_zero( PFPONUM a )
{
    return !(a.h | a.l);
}

static inline bool num_ge( PFPONUM a, PFPONUM b )
{
    return a.h > b.h || (a.h == b.h && a.l >= b.l);
}

/* a * mult + add */
static PFPONUM num_muladd( PFPONUM a, U32 mult, U32 add )
{
    U64 t0 = (a.l & 0xFFFFFFFF) * mult + add;
    U64 t1 = (a.l >> 32)        * mult + (t0 >> 32);

    a.h = a.h * mult + (t1 >> 32);
    a.l = (t1 << 32) | (t0 & 0xFFFFFFFF);
    return a;
}

/* Divide by a small number, return the remainder */
static U32 num_div( PFPONUM* a, U32 div )
{
    U64 t1, t0, h = a->h;

    a->h =   h / div;
    t1   = ((h % div) << 32) | (a->l >> 32);
    t0   = ((t1 % div) << 32) | (a->l & 0xFFFFFFFF);
    a->l = ((t1 / div) << 32) | (t0 / div);
    return (U32)(t0 % div);
}

static PFPONUM num_pow( int radix, int n )
{
    PFPONUM a = { 0, 1 };

    if (radix != 10)
        return num_shl( a, radix == 16 ? 4 * n : n );
    while (n--)
        a = num_muladd( a, 10, 0 );
    return a;
}

/* The largest number with n digits */
static PFPONUM num_max( int radix, int n )
{
    PFPONUM a = num_pow( radix, n );

    if (!a.l--)
        a.h--;
    return a;
}

/*-------------------------------------------------------------------*/
/* Big integers: 32-bit words, the least significant word first      */
/*-------------------------------------------------------------------*/
/* The extended formats need the biggest ones: 5**6176, the divisor  */
/* for the smallest DFP numbers, has 14341 bits. The dividend can    */
/* have 128 bits more, plus 63 bits and one word for the division.   */
/*-------------------------------------------------------------------*/
#define BIGWORDS    460

typedef struct PFPOBIG { int n; U32 w[ BIGWORDS ]; } PFPOBIG;

static void big_mul( PFPOBIG* a, U32 mult )
{
    U64 t = 0;
    int i;

    for (i=0; i < a->n; i++)
    {
        t += (U64) a->w[i] * mult;
        a->w[i] = (U32) t;
        t >>= 32;
    }
    if (t)
        a->w[ a->n++ ] = (U32) t;
}

/* a = num * 5**n, num not zero */
static void big_set( PFPOBIG* a, PFPONUM num, int n )
{
    a->w[0] = (U32) num.l; a->w[1] = (U32) (num.l >> 32);
    a->w[2] = (U32) num.h; a->w[3] = (U32) (num.h >> 32);
    for (a->n = 4; !a->w[ a->n - 1 ]; a->n--);

    for (; n >= 13; n -= 13)
        big_mul( a, 1220703125 );               /* 5**13             */
    for (; n > 0; n--)
        big_mul( a, 5 );
}

static void big_shl( PFPOBIG* a, int shift )
{
    int words = shift / 32;

    big_mul( a, (U32)1 << (shift % 32) );
    if (words)
    {
        memmove( &a->w[ words ], a->w, a->n * sizeof( U32 ));
        memset( a->w, 0, words * sizeof( U32 ));
        a->n += words;
    }
}

/* Returns true if a bit that is not zero was lost */
static bool big_shr( PFPOBIG* a, int shift )
{
    int  i, words = shift / 32;
    U64  t = 0;
    bool lost = false;

    if (words > a->n)
        words = a->n;
    for (i=0; i < words; i++)
        lost |= a->w[i] != 0;
    a->n -= words;
    memmove( a->w, &a->w[ words ], a->n * sizeof( U32 ));

    for (i = a->n - 1; i >= 0; i--)
    {
        t = (t << 32) | a->w[i];
        a->w[i] = (U32) (t >> (shift % 32));
    }
    return lost || (t & (((U64)1 << (shift % 32)) - 1));
}

/*-------------------------------------------------------------------*/
/* Quotient of num * 5**n * 2**shift, which must be less than 2**128.*/
/* *lost is set to true if there is a remainder.                     */
/*-------------------------------------------------------------------*/
static PFPONUM big_quotient( PFPONUM num, int n, int shift, bool* lost )
{
    static const PFPONUM one = { 0, 1 };
    PFPONUM q = { 0, 0 };
    PFPOBIG a, d;
    U64     t, qhat, rhat, borrow;
    U32     top;
    int     i, j, norm;

    /* Between HFP and BFP, all bits fit in 128 bits */
    if (!n)
    {
        *lost = shift < 0 && !num_zero( num_low( num, -shift ));
        return shift < 0 ? num_shr( num, -shift ) : num_shl( num, shift );
    }

    if (n > 0)
    {
        *lost = false;
        big_set( &a, num, n );
        if (shift > 0)
            big_shl( &a, shift );
        else
            *lost = big_shr( &a, -shift );
        for (i = a.n - 1; i >= 0; i--)
        {
            q = num_shl( q, 32 );
            q.l |= a.w[i];
        }
        return q;
    }

    /* Shift both numbers until the first bit of the divisor is one
       and the divisor has at least two words */
    big_set( &d, one, -n );
    if (shift < 0)
    {
        big_shl( &d, -shift );
        shift = 0;
    }
    norm = d.n == 1 ? 32 : 0;
    for (top = d.w[ d.n - 1 ]; !(top & 0x80000000); top <<= 1)
        norm++;
    big_shl( &d, norm );
    big_set( &a, num, 0 );
    big_shl( &a, shift + norm );
    a.w[ a.n ] = 0;

    /* Knuth, The Art of Computer Programming, volume 2, 4.3.1, D */
    for (j = a.n - d.n; j >= 0; j--)
    {
        t    = ((U64) a.w[ j + d.n ] << 32) | a.w[ j + d.n - 1 ];
        qhat = t / d.w[ d.n - 1 ];
        rhat = t % d.w[ d.n - 1 ];
        while (qhat >> 32 || qhat * d.w[ d.n - 2 ] > ((rhat << 32) | a.w[ j + d.n - 2 ]))
        {
            qhat--;
            rhat += d.w[ d.n - 1 ];
            if (rhat >> 32)
                break;
        }
        for (borrow = t = 0, i=0; i <= d.n; i++)
        {
            t += i < d.n ? qhat * d.w[i] : 0;
            borrow = (U64) a.w[ i + j ] - (t & 0xFFFFFFFF) - borrow;
            a.w[ i + j ] = (U32) borrow;
            borrow = borrow >> 63;
            t >>= 32;
        }
        if (borrow)
        {
            qhat--;
            for (t = 0, i=0; i <= d.n; i++)
            {
                t += (U64) a.w[ i + j ] + (i < d.n ? d.w[i] : 0);
                a.w[ i + j ] = (U32) t;
                t >>= 32;
            }
        }
        q = num_shl( q, 32 );
        q.l |= qhat;
    }
    for (*lost = false, i=0; i < a.n; i++)
        *lost |= a.w[i] != 0;
    return q;
}

/*-------------------------------------------------------------------*/
/* Decode a floating-point datum, right aligned in x                 */
/*-------------------------------------------------------------------*/
typedef enum { PFPO_NUMBER, PFPO_INF, PFPO_QNAN, PFPO_SNAN } PFPOKIND;

typedef struct PFPOVAL
{
    PFPOKIND  kind;
    bool      neg;
    PFPONUM   coef;         /* coef * radix**exp, or payload of NaN  */
    int       exp;
}
PFPOVAL;

/* The payload of a BFP NaN is an integer with its bits reversed */
static PFPONUM reverse_bits128( PFPONUM a, int n )
{
    PFPONUM r = { 0, 0 };

    for (; n; n--)
    {
        r = num_shl( r, 1 );
        r.l |= a.l & 1;
        a = num_shr( a, 1 );
    }
    return r;
}

static void pfpo_decode( const PFPOFMT* f, PFPONUM x, PFPOVAL* v )
{
    PFPONUM fraction = num_low( x, f->fbits );
    int     e, i, digit, ebits;

    v->kind = PFPO_NUMBER;
    v->neg  = num_shr( x, f->width - 1 ).l;

    if (f->radix == 16)
    {
        if (f->width == 128)
        {
            /* The sign and characteristic of the second half are ignored */
            fraction   = num_shl( num_low( num_shr( x, 64 ), 56 ), 56 );
            fraction.l |= x.l & 0x00FFFFFFFFFFFFFFULL;
        }
        v->coef = fraction;
        v->exp  = (int)(num_shr( x, f->width - 8 ).l & 0x7F) + f->emin;
    }
    else if (f->radix == 2)
    {
        ebits   = f->width - 1 - f->fbits;
        e       = (int) num_shr( x, f->fbits ).l & ((1 << ebits) - 1);
        v->coef = fraction;
        v->exp  = f->emin;

        if (e == (1 << ebits) - 1)
        {
            if (num_zero( fraction ))
                v->kind = PFPO_INF;
            else
            {
                v->kind = num_shr( fraction, f->fbits - 1 ).l ? PFPO_QNAN : PFPO_SNAN;
                v->coef = reverse_bits128( fraction, f->fbits - 1 );
            }
        }
        else if (e)
        {
            v->coef = num_or( fraction, num_pow( 2, f->fbits ));
            v->exp += e - 1;
        }
    }
    else /* (f->radix == 10) */
    {
        ebits = f->width - 6 - f->fbits;
        e     = (int) num_shr( x, f->fbits ).l & ((1 << ebits) - 1);
        i     = (int) num_shr( x, f->width - 6 ).l & 0x1F;

        if (i < 24)
        {
            digit = i & 7;
            e    |= (i >> 3) << ebits;
        }
        else
        {
            digit = 8 + (i & 1);
            e    |= ((i >> 1) & 3) << ebits;
        }
        if (i == 30)
            v->kind = PFPO_INF;
        if (i == 31)
        {
            v->kind = num_shr( x, f->width - 7 ).l & 1 ? PFPO_SNAN : PFPO_QNAN;
            digit = 0;
        }
        v->coef.h = 0;
        v->coef.l = digit;
        for (i = f->fbits - 10; i >= 0; i -= 10)
            v->coef = num_muladd( v->coef, 1000, DPD2BIN[ num_shr( fraction, i ).l & 0x3FF ] );
        v->exp = e + f->emin;
    }
}

/*-------------------------------------------------------------------*/
/* Encode a floating-point datum, right aligned in the result        */
/*-------------------------------------------------------------------*/
static PFPONUM pfpo_encode( const PFPOFMT* f, const PFPOVAL* v )
{
    PFPONUM x    = v->coef;
    PFPONUM sign = { 0, v->neg };
    PFPONUM t    = { 0, 0 };
    int     i, ebits;

    if (f->radix == 16)
    {
        t.l = num_zero( x ) ? 0 : v->exp - f->emin;
        if (f->width == 128)
        {
            /* Make room for the sign and characteristic of the second half */
            x.h = (x.h << 8) | (x.l >> 56);
            x.l = (x.l & 0x00FFFFFFFFFFFFFFULL) | (sign.l << 63);
            if (!num_zero( v->coef ))
                x.l |= ((t.l - 14) & 0x7F) << 56;
        }
        t = num_shl( t, f->width - 8 );
    }
    else if (f->radix == 2)
    {
        if (v->kind == PFPO_NUMBER)
        {
            if (num_ge( x, num_pow( 2, f->fbits )))
                t.l = v->exp - f->emin + 1;
            x = num_low( x, f->fbits );
        }
        else
        {
            t.l = ((U64)1 << (f->width - 1 - f->fbits)) - 1;
            if (v->kind != PFPO_INF)
            {
                /* (a payload that does not fit becomes zero) */
                if (num_ge( x, num_pow( 2, f->fbits - 1 )))
                    x.h = x.l = 0;
                x = num_or( reverse_bits128( x, f->fbits - 1 ), num_pow( 2, f->fbits - 1 ));
            }
        }
        t = num_shl( t, f->fbits );
    }
    else /* (f->radix == 10) */
    {
        PFPONUM c = x;
        x = t;
        for (i=0; i < f->fbits; i += 10)
        {
            t.l = BIN2DPD[ num_div( &c, 1000 )];
            x   = num_or( x, num_shl( t, i ));
        }
        t.l = v->exp - f->emin;
        ebits = f->width - 6 - f->fbits;
        if (v->kind == PFPO_INF)
            t.l = 30 << ebits;
        else if (v->kind != PFPO_NUMBER)
        {
            if (!num_zero( c ))
                x.h = x.l = 0;
            t.l = 31 << ebits;
        }
        else
        {
            i   = (int) (t.l >> ebits);
            i   = c.l < 8 ? (i << 3) | (int) c.l : 24 | (i << 1) | ((int) c.l & 1);
            t.l = (t.l & ((1 << ebits) - 1)) | ((U64)i << ebits);
        }
        t = num_shl( t, f->fbits );
    }
    return num_or( num_or( x, t ), num_shl( sign, f->width - 1 ));
}

/*-------------------------------------------------------------------*/
/* Rounding                                                          */
/*-------------------------------------------------------------------*/
/* What was lost at the right of the coefficient, in units of its    */
/* last digit                                                        */
typedef enum { LOST_NOTHING, LOST_BELOW_HALF, LOST_HALF, LOST_ABOVE_HALF } PFPOLOST;

/* Drop the last digit of the coefficient */
static PFPOLOST pfpo_drop( PFPOVAL* v, int radix, PFPOLOST lost )
{
    int digit = (int) num_div( &v->coef, radix );

    v->exp++;
    if (!digit)
        return lost ? LOST_BELOW_HALF : LOST_NOTHING;
    if (digit * 2 == radix)
        return lost ? LOST_ABOVE_HALF : LOST_HALF;
    return digit * 2 < radix ? LOST_BELOW_HALF : LOST_ABOVE_HALF;
}

/* Round to a multiple of the last digit; returns true if the magnitude
   was incremented. rm is a rounding mode as in the FPC register. */
static bool pfpo_round( PFPOVAL* v, const PFPOFMT* f, PFPOLOST lost, int rm )
{
    bool    incr = false;
    PFPONUM t    = v->coef;

    if (lost) switch (rm)
    {
    case 0: incr = lost == LOST_ABOVE_HALF || (lost == LOST_HALF && (t.l & 1)); break;
    case 1:                                     break;  /* toward 0  */
    case 2: incr = !v->neg;                     break;  /* toward +  */
    case 3: incr =  v->neg;                     break;  /* toward -  */
    case 4: incr = lost >= LOST_HALF;           break;  /* ties away */
    case 5: incr = lost == LOST_ABOVE_HALF;     break;  /* ties to 0 */
    case 6: incr = true;                        break;  /* away      */
    case 7:                        /* prepare for shorter precision  */
        incr = f->radix == 10 ? num_div( &t, 10 ) % 5 == 0 : !(t.l & 1);
        break;
    }
    if (incr)
    {
        v->coef = num_muladd( v->coef, 1, 1 );
        if (num_ge( v->coef, num_pow( f->radix, f->digits )))
            pfpo_drop( v, f->radix, LOST_NOTHING );
    }
    return incr;
}

/*-------------------------------------------------------------------*/
/* Convert a floating-point number to another radix                  */
/*-------------------------------------------------------------------*/
typedef struct PFPORES
{
    PFPONUM  num;           /* Result, right aligned                 */
    S32      rc;            /* Return code (signed scaling exponent) */
    U32      flags;         /* IEEE flags to set in the FPC register */
    BYTE     dxc;           /* Data exception code or zero           */
}
PFPORES;

static void pfpo_convert( const PFPOFMT* to, const PFPOFMT* from, PFPONUM src,
                          BYTE optbits, U32 fpc, PFPORES* res )
{
    PFPOVAL  v;
    PFPOLOST lost     = LOST_NOTHING;
    bool     incr     = false;
    bool     inexact  = false;
    bool     quantum  = false;
    bool     bit58    = GR0_58( optbits ) != 0;
    bool     bit59    = GR0_59( optbits ) != 0;
    bool     tiny, remainder;
    double   digits;
    int      exp, rm  = GR0_RM( optbits );
    U32      trapmask = 0;              /* Overflow or underflow     */
    BYTE     trapdxc  = 0;

    static const double log2_10 = 3.3219280948873623;

    rm = rm == 0 ? (int) ((fpc & FPC_DRM) >> FPC_DRM_SHIFT)
       : rm == 1 ? (int)  (fpc & FPC_BRM_3BIT) : rm - 8;

    memset( res, 0, sizeof( *res ));
    pfpo_decode( from, src, &v );

    /* Infinity and NaN */
    if (v.kind != PFPO_NUMBER)
    {
        if (to->radix == 16)
        {
            v.neg = v.neg && v.kind == PFPO_INF;
            goto invalid_hmax;
        }
        if (v.kind == PFPO_INF)
            v.coef.h = v.coef.l = 0;
        if (v.kind == PFPO_SNAN)
            goto invalid;
        res->num = pfpo_encode( to, &v );
        return;
    }

    if (num_zero( v.coef ))
        v.exp = to->radix == 10 && !bit59 ? to->emax : 0;
    else
    {
        /* Get one to three digits more than the precision of the target.
           The number of digits before the point can be one too low.    */
        for (exp = -1, src = v.coef; !num_zero( src ); src = num_shr( src, 1 ))
            exp++;
        digits = exp + v.exp * (from->radix == 10 ? log2_10 : from->radix == 16 ? 4.0 : 1.0);
        digits /= to->radix == 10 ? log2_10 : to->radix == 16 ? 4.0 : 1.0;
        exp = (int) digits;
        if (exp > digits)
            exp--;
        exp -= to->digits + 1;

        v.coef = big_quotient( v.coef,
            (from->radix == 10 ? v.exp : 0) - (to->radix == 10 ? exp : 0),
            v.exp * (from->radix == 16 ? 4 : 1) - exp * (to->radix == 16 ? 4 : 1),
            &remainder );
        v.exp = exp;
        lost = remainder ? LOST_BELOW_HALF : LOST_NOTHING;

        /* Drop the digits that do not fit */
        src = num_pow( to->radix, to->digits );
        while (num_ge( v.coef, src ))
            lost = pfpo_drop( &v, to->radix, lost );

        /* IEEE tininess is detected before rounding. The result is
           denormalized, unless the underflow exception traps. */
        tiny = v.exp < to->emin && to->radix != 16;
        if (tiny && !(fpc & FPC_MASK_IMU))
        {
            while (v.exp < to->emin && !num_zero( v.coef ))
                lost = pfpo_drop( &v, to->radix, lost );
            if (v.exp < to->emin)
            {
                lost  = LOST_BELOW_HALF;
                v.exp = to->emin;
            }
        }
        incr    = pfpo_round( &v, to, lost, rm );
        inexact = lost != LOST_NOTHING;

        if (v.exp > to->emax)
        {
            /* Overflow */
            if (to->radix == 16 && !bit58)
                goto invalid_hmax;
            res->flags = FPC_FLAG_SFO;
            trapmask   = FPC_MASK_IMO;
            trapdxc    = DXC_IEEE_OF_EXACT;
        }
        else if (to->radix == 16 ? v.exp < to->emin
                                 : tiny && (inexact || (fpc & FPC_MASK_IMU)))
        {
            /* Underflow */
            if (to->radix != 16 || bit59)
            {
                res->flags = FPC_FLAG_SFU;
                trapmask   = FPC_MASK_IMU;
                trapdxc    = DXC_IEEE_UF_EXACT;
            }
            if (to->radix == 16 && !(fpc & trapmask))
            {
                v.coef.h = v.coef.l = 0;
                inexact  = true;
                incr     = false;
            }
        }

        if (fpc & trapmask)
        {
            /* Scale the result to a value from 1 to less than the radix */
            res->flags = 0;
            res->rc    = v.exp + to->digits - 1;
            res->dxc   = trapdxc | (inexact ? 0x08 : 0) | (incr ? 0x04 : 0);
            v.exp      = 1 - to->digits;
            res->num   = pfpo_encode( to, &v );
            return;
        }

        if (v.exp > to->emax)
        {
            /* Infinity or the largest number */
            inexact = true;
            incr    = to->radix != 16 && rm != 1 && rm != 7 && rm != (v.neg ? 2 : 3);
            v.exp   = to->emax;
            if (incr)
            {
                v.kind   = PFPO_INF;
                v.coef.h = v.coef.l = 0;
            }
            else
            {
                v.coef = num_max( to->radix, to->digits );
            }
        }
    }

    if (to->radix == 10)
    {
        /* Select the quantum of an exact result: the largest one, or
           the one nearest to 1 */
        if (!inexact && !num_zero( v.coef ))
        {
            for (src = v.coef; v.exp < (bit59 ? 0 : to->emax) && !num_div( &src, 10 ); v.coef = src)
                v.exp++;
            while (bit59 && v.exp > 0
                && !num_ge( src = num_muladd( v.coef, 10, 0 ), num_pow( 10, to->digits )))
            {
                v.coef = src;
                v.exp--;
            }
        }
        quantum = bit58 && (inexact || (bit59 && v.exp > 0));
    }
    res->num = pfpo_encode( to, &v );

    if (inexact && !GR0_IS( optbits ))
    {
        if (fpc & FPC_MASK_IMX)
        {
            res->dxc = incr ? DXC_IEEE_INEXACT_INCR : DXC_IEEE_INEXACT_TRUNC;
            return;
        }
        res->flags |= FPC_FLAG_SFX;
    }
    if (quantum)
    {
        if (fpc & FPC_MASK_IMQ)
            res->dxc = DXC_DFP_QUANTUM;
        else
            res->flags |= FPC_FLAG_SFQ;
    }
    return;

invalid_hmax:

    /* The largest HFP number */
    v.coef = num_max( 16, to->digits );
    v.exp  = to->emax;

invalid:

    res->num = pfpo_encode( to, &v );
    if (fpc & FPC_MASK_IMI)
        res->dxc = DXC_IEEE_INVALID_OP;
    else
        res->flags = FPC_FLAG_SFI;
}

#endif /* !defined( _PFPO_ARCH_INDEPENDENT_ ) */

/*-------------------------------------------------------------------*/
/* 010A PFPO  - Perform Floating Point Operation                 [E] */
/*-------------------------------------------------------------------*/
DEF_INST( perform_floating_point_operation )
{
    BYTE optbits      = regs->GR_LHLCL(0);
    const PFPOFMT* to   = PFPO_FORMAT( GR0_OFC1( regs ));
    const PFPOFMT* from = PFPO_FORMAT( GR0_OFC2( regs ));
    bool    valid;
    PFPONUM src;
    PFPORES res;

    E( inst, regs );
    TXFC_INSTR_CHECK( regs );

    /* DXC 1 if the AFP-register control is zero, for any register */
    HFPREG_CHECK( 1, regs );

    /* Only different radixes can be converted. For BFP targets, bits 58
       and 59 must be zero. The DFP quantum-permission control needs the
       floating-point extension facility. */
    valid = 1
        && GR0_OTC( regs ) == 1
        && to->radix && from->radix && to->radix != from->radix
        && (GR0_RM( optbits ) < 2 || GR0_RM( optbits ) > 7)
        && !(to->radix == 2 && (GR0_58( optbits ) || GR0_59( optbits )))
        && !(to->radix == 10 && GR0_58( optbits )
             && !FACILITY_ENABLED( 037_FP_EXTENSION, regs ));

    if (GR0_T( regs ))
    {
        regs->GR_L(1) = 0;
        regs->psw.cc  = valid ? 0 : 3;
        return;
    }
    if (!valid)
        ARCH_DEP( program_interrupt )( regs, PGM_SPECIFICATION_EXCEPTION );

    src.h = regs->FPR_L(4);
    src.l = regs->FPR_L(6);
    pfpo_convert( to, from, num_shr( src, 128 - from->width ), optbits, regs->fpc, &res );

    /* An invalid operation that traps is suppressed */
    if (res.dxc != DXC_IEEE_INVALID_OP)
    {
        if (to->width == 32)
            regs->FPR_S(0) = (U32) res.num.l;
        else if (to->width == 64)
            regs->FPR_L(0) = res.num.l;
        else
        {
            regs->FPR_L(0) = res.num.h;
            regs->FPR_L(2) = res.num.l;
        }
        regs->GR_L(1)  = (U32) res.rc;
        regs->fpc     |= res.flags;
    }

    if (res.dxc)
    {
        regs->fpc = (regs->fpc & ~FPC_DXC) | ((U32) res.dxc << FPC_DXC_SHIFT);

        /* The alternate action is only for overflow and underflow */
        if (GR0_AE( optbits ) && (res.dxc & (FPC_DXC_O | FPC_DXC_U) >> FPC_DXC_SHIFT))
        {
            regs->psw.cc = 2;
            return;
        }
        regs->dxc = res.dxc;
        ARCH_DEP( program_interrupt )( regs, PGM_DATA_EXCEPTION );
    }
    regs->psw.cc = res.flags ? 1 : 0;

} /* end DEF_INST( perform_floating_point_operation ) */

#endif /* defined( FEATURE_044_PFPO_FACILITY ) */

#if !defined( _GEN_ARCH )

  #if defined(              _ARCH_NUM_1 )
    #define   _GEN_ARCH     _ARCH_NUM_1
    #include "pfpo.c"
  #endif

  #if defined(              _ARCH_NUM_2 )
    #undef    _GEN_ARCH
    #define   _GEN_ARCH     _ARCH_NUM_2
    #include "pfpo.c"
  #endif

#endif /* !defined( _GEN_ARCH ) */
