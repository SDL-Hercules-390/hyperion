/* DFLTCC_CODEC_TEST.C   Checks dfltcc_codec.h against the host zlib.

   Not part of "make check". From the source directory, with the build
   directory (the one holding config.h) in B:

     gcc -DHAVE_CONFIG_H -D_GNU_SOURCE -g -O1 -fsanitize=address,undefined -I$B -I. \
         tests/dfltcc_codec_test.c -lz -o dfltcc_codec_test
     ./dfltcc_codec_test
*/
#include "hstdinc.h"
#include <zlib.h>
#include "dfltcc_codec.h"

#undef  CHECK
#define CHECK( c )                                                    \
  do { if (!(c)) { printf( "%s:%d: failed: %s\n", __FILE__,           \
                           __LINE__, #c ); exit( 1 ); } } while (0)

static uint32_t rnd_state = 1;
static uint32_t rnd( void )                     /* fixed sequence    */
{
    rnd_state = rnd_state * 1103515245u + 12345u;
    return rnd_state >> 8;
}

/*------------------------- test data -------------------------------*/

enum { K_EMPTY, K_ONE, K_TEXT, K_ZERO, K_RANDOM, K_MIXED, K_LAST };

static uint8_t* make_data( int kind, size_t* n )
{
    static const size_t sizes[ K_LAST ] = { 0, 1, 100000, 300000, 70000, 150000 };
    static const char* words[] = { "the ", "storage ", "operand ", "is ",
        "processed ", "register ", "block ", "of ", "data\n", "Huffman " };
    size_t i = 0, k;
    uint8_t* p = malloc( sizes[ kind ] + 1 );

    *n = sizes[ kind ];
    while (i < *n)
    {
        if (kind == K_ZERO)        p[i++] = 0;
        else if (kind == K_RANDOM || kind == K_ONE
              || (kind == K_MIXED && (i / 5000) % 2))
                                   p[i++] = (uint8_t) rnd();
        else
        {
            const char* w = words[ rnd() % 10 ];
            for (k = 0; w[k] && i < *n; k++) p[i++] = (uint8_t) w[k];
        }
    }
    return p;
}

static uint8_t* zdeflate( const uint8_t* p, size_t n, int level, int strategy, size_t* zn )
{
    z_stream z;
    uint8_t* out;
    memset( &z, 0, sizeof( z ));
    CHECK( deflateInit2( &z, level, Z_DEFLATED, -15, 9, strategy ) == Z_OK );
    *zn = deflateBound( &z, n );
    out = malloc( *zn );
    z.next_in  = (uint8_t*) p;  z.avail_in  = (uInt) n;
    z.next_out = out;           z.avail_out = (uInt) *zn;
    CHECK( deflate( &z, Z_FINISH ) == Z_STREAM_END );
    *zn = z.total_out;
    deflateEnd( &z );
    return out;
}

/*------------------------- expansion -------------------------------*/

static void xinit( DFLTCC_XPND* x, DFLTCC_DHT* dht, const uint8_t* in, size_t n, uint8_t* win, size_t cap )
{
    memset( x, 0, sizeof( *x ));
    x->in = in;    x->bitend = (uint64_t) n * 8;
    x->win = win;  x->outend = (uint32_t) cap;
    x->dht = dht;
}

static void t_roundtrip( void )
{
    int kind, m;
    for (kind = 0; kind < K_LAST; kind++)
    {
        size_t n, zn;
        uint8_t* p = make_data( kind, &n );
        for (m = 0; m < 4; m++)
        {
            static const int lev[] = { 0, 1, 9, 9 };
            uint8_t* z = zdeflate( p, n, lev[m], m == 3 ? Z_FIXED : Z_DEFAULT_STRATEGY, &zn );
            uint8_t* w = malloc( n + 1 );
            DFLTCC_DHT dht;
            DFLTCC_XPND x;
            xinit( &x, &dht, z, zn, w, n );
            CHECK( dfltcc_expand( &x ) == DX_DONE );
            CHECK( x.outpos == n && !memcmp( w, p, n ));
            CHECK( (x.bitpos + 7) / 8 == zn );
            free( w );
            free( z );
        }
        free( p );
    }
}

static void t_split( void )
{
    size_t n, zn;
    uint8_t* p = make_data( K_MIXED, &n );
    int lev, mode;
    for (lev = 0; lev < 10; lev += 9) for (mode = 0; mode < 2; mode++)
    {
        uint8_t* z = zdeflate( p, n, lev, Z_DEFAULT_STRATEGY, &zn );
        uint8_t* w = malloc( n + 1 );
        DFLTCC_DHT dht;
        DFLTCC_XPND x;
        int rc;
        xinit( &x, &dht, z, zn, w, n );
        if (mode) x.outend = 0; else x.bitend = 0;
        while ((rc = dfltcc_expand( &x )) != DX_DONE)
        {
            if (mode)
            {
                CHECK( rc == DX_NEEDOUT && x.outpos == x.outend && x.outend < n );
                x.outend++;
            }
            else
            {
                CHECK( rc == DX_NEEDIN && x.bitend < zn * 8 );
                CHECK( x.bitend - x.bitpos < DFLTCC_PEND * 8 );
                x.bitend += 8;
            }
        }
        CHECK( x.outpos == n && !memcmp( w, p, n ));
        free( w );
        free( z );
    }
    free( p );
}

static void t_checks( void )
{
    size_t n;
    uint8_t* p = make_data( K_MIXED, &n );
    uint32_t c = dfltcc_crc32( 0, p, 777 ), a = dfltcc_adler32( 1, p, 777 );
    CHECK( c == crc32( 0, p, 777 ) && a == adler32( 1, p, 777 ));
    CHECK( dfltcc_crc32  ( c, p + 777, n - 777 ) == crc32  ( 0, p, (uInt) n ));
    CHECK( dfltcc_adler32( a, p + 777, n - 777 ) == adler32( 1, p, (uInt) n ));
    memset( p, 0xFF, n );
    CHECK( dfltcc_adler32( 1, p, n ) == adler32( 1, p, (uInt) n ));
    free( p );
}

/*------------------------- invalid input ---------------------------*/

typedef struct { uint8_t b[ 400 ]; int n; } BITS;

static void put( BITS* s, uint32_t v, int n )   /* LSB first         */
{
    for (; n--; v >>= 1, s->n++) if (v & 1) s->b[ s->n / 8 ] |= 1 << (s->n % 8);
}
static void huf( BITS* s, uint32_t v, int n )   /* MSB first         */
{
    while (n--) put( s, v >> n & 1, 1 );
}

static int oesc( const BITS* s )
{
    uint8_t w[ 4096 ];
    DFLTCC_DHT dht;
    DFLTCC_XPND x;
    xinit( &x, &dht, s->b, sizeof( s->b ), w, sizeof( w ));
    if (dfltcc_expand( &x ) != DX_ERROR) return 0;
    CHECK( !x.outpos || s->b[0] != 0x07 );
    return x.oesc;
}

/* Dynamic header whose code-length codes are: 0 and 18 -> per "cl" */
static BITS dyn( int hlit, int hdist, const char* cl )
{
    static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    BITS s;
    int i;
    memset( &s, 0, sizeof( s ));
    put( &s, 5, 3 ); put( &s, hlit, 5 ); put( &s, hdist, 5 ); put( &s, 15, 4 );
    for (i = 0; i < 19; i++) put( &s, cl[ order[i] ] - '0', 3 );
    return s;
}

static void t_errors( void )
{
    BITS s;
    /* index                0123456789abcdefghi */
    static const char A[] = "2200000000000000022";  /* 0,1,17,18 = 00,01,10,11 */
    static const char B[] = "2000000000000000222";  /* 0,16,17,18 = 00,01,10,11 */

    memset( &s, 0, sizeof( s )); s.b[0] = 0x07;                    CHECK( oesc( &s ) == 0x11 );
    memset( &s, 0, sizeof( s )); s.b[0] = 0x01; s.b[1] = 0x01;     CHECK( oesc( &s ) == 0x12 );
    s = dyn( 30,  0, A );                                          CHECK( oesc( &s ) == 0x22 );
    s = dyn(  0, 30, A );                                          CHECK( oesc( &s ) == 0x23 );
    s = dyn(  0,  0, "1110000000000000000" );                      CHECK( oesc( &s ) == 0x24 );
    s = dyn(  0,  0, B ); huf( &s, 1, 2 );                         CHECK( oesc( &s ) == 0x26 );
    /* only length 0 = code "0" exists, code "1" is undefined */
    s = dyn(  0,  0, "1000000000000000000" ); huf( &s, 0x7FFF, 15 );  CHECK( oesc( &s ) == 0x27 );
    /* 138 + 119 zeros: literals and EOB all zero, then one distance */
    s = dyn(  0,  0, A ); huf( &s, 3, 2 ); put( &s, 127, 7 ); huf( &s, 3, 2 ); put( &s, 108, 7 );
    huf( &s, 1, 2 );                                               CHECK( oesc( &s ) == 0x28 );
    /* same zeros for 0-255, EOB = 1, then an undefined code */
    s = dyn(  0,  0, "2200000000000000002" ); huf( &s, 2, 2 ); put( &s, 127, 7 ); huf( &s, 2, 2 );
    put( &s, 107, 7 ); huf( &s, 1, 2 ); huf( &s, 0x7FFF, 15 );     CHECK( oesc( &s ) == 0x29 );
    s = dyn(  0,  0, A ); huf( &s, 3, 2 ); put( &s, 127, 7 ); huf( &s, 3, 2 ); put( &s, 127, 7 );
                                                                   CHECK( oesc( &s ) == 0x2A );
    /* three symbols of length 1 in the literal tree */
    s = dyn(  0,  0, A ); huf( &s, 1, 2 ); huf( &s, 1, 2 ); huf( &s, 3, 2 ); put( &s, 127, 7 );
    huf( &s, 3, 2 ); put( &s, 105, 7 ); huf( &s, 1, 2 ); huf( &s, 0, 2 );
                                                                   CHECK( oesc( &s ) == 0x2B );
    /* literal tree 1,0..0,EOB 1; three distances of length 1 */
    s = dyn(  0,  2, A ); huf( &s, 1, 2 ); huf( &s, 3, 2 ); put( &s, 127, 7 );
    huf( &s, 3, 2 ); put( &s, 106, 7 ); huf( &s, 1, 2 ); huf( &s, 1, 2 ); huf( &s, 1, 2 ); huf( &s, 1, 2 );
                                                                   CHECK( oesc( &s ) == 0x2D );
    /* under-full literal tree (EOB only) is accepted until an undefined code is used */
    s = dyn(  0,  0, A ); huf( &s, 3, 2 ); put( &s, 127, 7 ); huf( &s, 3, 2 ); put( &s, 107, 7 );
    huf( &s, 1, 2 ); huf( &s, 0, 2 ); huf( &s, 0x7FFF, 15 );       CHECK( oesc( &s ) == 0x31 );

    memset( &s, 0, sizeof( s )); put( &s, 3, 3 ); huf( &s, 0xC6, 8 );  CHECK( oesc( &s ) == 0x31 );
    memset( &s, 0, sizeof( s )); put( &s, 3, 3 ); huf( &s, 0x31, 8 ); huf( &s, 1, 7 ); huf( &s, 0x1E, 5 );
                                                                   CHECK( oesc( &s ) == 0x32 );
    memset( &s, 0, sizeof( s )); put( &s, 3, 3 ); huf( &s, 0x31, 8 ); huf( &s, 1, 7 ); huf( &s, 1, 5 );
                                                                   CHECK( oesc( &s ) == 0x40 );
}

/* Both encodings of length 258 (programming note 18) */
static void t_len258( void )
{
    int alt;
    for (alt = 0; alt < 2; alt++)
    {
        uint8_t w[ 259 ];
        DFLTCC_DHT dht;
        DFLTCC_XPND x;
        BITS s;
        int i;
        memset( &s, 0, sizeof( s ));
        put( &s, 3, 3 ); huf( &s, 0x30 + 'A', 8 );
        if (alt) { huf( &s, 0xC4, 8 ); put( &s, 31, 5 ); } else huf( &s, 0xC5, 8 );
        huf( &s, 0, 5 ); huf( &s, 0, 7 );
        xinit( &x, &dht, s.b, sizeof( s.b ), w, sizeof( w ));
        CHECK( dfltcc_expand( &x ) == DX_DONE && x.outpos == 259 );
        for (i = 0; i < 259; i++) CHECK( w[i] == 'A' );
    }
}

static void t_fuzz( void )
{
    enum { CAP = 8192 };
    int i, j, ok = 0;
    for (i = 0; i < 200000; i++)
    {
        size_t n, zn;
        static uint8_t* src[2];
        static size_t srcn[2];
        uint8_t *z, *w, *v;
        DFLTCC_DHT dht;
        DFLTCC_XPND x;
        z_stream s;
        int rc, zrc;

        if (!src[0]) { src[0] = make_data( K_TEXT, &srcn[0] ); src[1] = make_data( K_MIXED, &srcn[1] ); }
        n = 1 + rnd() % 1500;
        z = zdeflate( src[i & 1] + rnd() % (srcn[i & 1] - 1500), n, (int)(rnd() % 10),
                      i % 5 ? Z_DEFAULT_STRATEGY : Z_FIXED, &zn );
        z = realloc( z, zn );                   /* exact size for ASan */
        for (j = rnd() % 8; j >= 0; j--) z[ rnd() % zn ] ^= 1 << (rnd() % 8);
        w = malloc( CAP );
        v = malloc( CAP );
        xinit( &x, &dht, z, zn, w, CAP );
        rc = dfltcc_expand( &x );
        CHECK( x.outpos <= CAP && x.bitpos <= x.bitend && (rc != DX_ERROR || x.oesc));

        memset( &s, 0, sizeof( s ));
        inflateInit2( &s, -15 );
        s.next_in = z;  s.avail_in = (uInt) zn;  s.next_out = v;  s.avail_out = CAP;
        zrc = inflate( &s, Z_FINISH );
        if (zrc == Z_STREAM_END)
        {
            CHECK( rc == DX_DONE && x.outpos == s.total_out && !memcmp( w, v, x.outpos ));
            CHECK( (x.bitpos + 7) / 8 == s.total_in );
            ok++;
        }
        inflateEnd( &s );
        free( z ); free( w ); free( v );
    }
    CHECK( ok > 1000 );                         /* not vacuous       */
}

/*------------------------- dynamic tables --------------------------*/

static int full( const uint8_t* len, int n, int limit )     /* complete tree? */
{
    int i, sum = 0;
    for (i = 0; i < n; i++)
        if (len[i]) { CHECK( len[i] <= limit ); sum += 1 << (15 - len[i]); }
    return sum == 1 << 15;
}

static DFLTCC_LZ lz;

static void gdht1( const uint8_t* p, uint32_t n, int nonuniv )
{
    static const int order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    uint8_t cdht[ DFLTCC_PEND ], cl[19], seen[256] = {0};
    DFLTCC_DHT dht;
    uint32_t i, used = 0, cdhtl, hdr;

    memset( cdht, 0xFF, sizeof( cdht ));
    cdhtl = dfltcc_gdht( &lz, p, n, nonuniv, cdht );
    CHECK( cdhtl >= 42 && cdhtl <= 2283 );
    CHECK( dfltcc_dht_parse( cdht, 0, cdhtl, &dht, &used ) == 0 && used == cdhtl );
    for (i = cdhtl; i < DFLTCC_PEND * 8; i++) CHECK( !(cdht[i / 8] >> (i % 8) & 1) );

    hdr = cdht[0] | cdht[1] << 8;
    CHECK( (hdr & 31) == 29 && (hdr >> 5 & 31) == 29 );
    memset( cl, 0, sizeof( cl ));
    for (i = 0; i < (hdr >> 10 & 15) + 4; i++)
        cl[ order[i] ] = (uint8_t) (dfltcc_peek( cdht, 14 + 3 * i, cdhtl ) & 7);
    CHECK( full( cl, 19, 7 ) && full( dht.ll.len, 286, 15 ) && full( dht.dist.len, 30, 15 ));

    for (i = 0; i < n; i++) seen[ p[i] ] = 1;
    for (i = 0; i < 256; i++)
        if (!nonuniv) CHECK( dht.ll.len[i] ); else if (!seen[i]) CHECK( !dht.ll.len[i] );
    for (i = 256; i < 286; i++) CHECK( dht.ll.len[i] );
    for (i = 0; i < 30; i++)    CHECK( dht.dist.len[i] );
}

static void t_gdht( void )
{
    int kind, nu, i, j;
    uint32_t f[286], a, b, t;
    uint8_t len[286], *p;

    for (nu = 0; nu < 2; nu++)
        for (kind = K_ONE; kind < K_LAST; kind++)
        {
            size_t n;
            p = make_data( kind, &n );
            gdht1( p, (uint32_t) (n < 32768 ? n : 32768), nu );
            free( p );
        }

    /* Fibonacci frequencies need codes longer than the limits */
    for (i = 2; i <= 30; i++)
    {
        memset( f, 0, sizeof( f ));
        for (a = b = 1, j = 0; j < i; j++) { f[j] = a; t = a + b; a = b; b = t; }
        dfltcc_huff_lengths( f, 286, 15, len );  CHECK( full( len, 286, 15 ));
        if (i <= 19) { dfltcc_huff_lengths( f, 19, 7, len ); CHECK( full( len, 19, 7 )); }
    }
}

/*------------------------- compression -----------------------------*/

/* Compress in pieces of "step" bytes, one block, starting at bit "sbb" */
static void comp1( const uint8_t* p, size_t n, int table, uint32_t step, int sbb )
{
    size_t size = n * 2 + 1024, i, k;
    uint8_t *out = malloc( size ), *back = malloc( n + 1 ), *win = malloc( DFLTCC_HIST + DFLTCC_CHUNK );
    uint8_t cdht[ DFLTCC_PEND ];
    uint32_t used, cdhtl = 0;
    DFLTCC_DHT dht;
    DFLTCC_CMPR c;
    z_stream z;

    memset( &c, 0, sizeof( c ));
    memset( out, 0xFF, size );
    c.out = out;  c.cap = size * 8;  c.win = win;  c.lz = &lz;  c.dht = &dht;
    c.bitpos = sbb;

    if (table)
    {
        cdhtl = dfltcc_gdht( &lz, p, (uint32_t) (n < DFLTCC_HIST ? n : DFLTCC_HIST), 0, cdht );
        CHECK( !dfltcc_dht_parse( cdht, 0, cdhtl, &dht, &used ));
        dfltcc_put( out, &c.bitpos, 5, 3 );
        for (i = 0; i < cdhtl; i++) dfltcc_put( out, &c.bitpos, cdht[i / 8] >> (i % 8) & 1, 1 );
    }
    else
    {
        dfltcc_dht_fixed( &dht );
        dfltcc_put( out, &c.bitpos, 3, 3 );
    }
    for (i = 0; i < n; i += k)
    {
        uint32_t hist = (uint32_t) (i < DFLTCC_HIST ? i : DFLTCC_HIST);
        k = n - i < step ? n - i : step;
        memcpy( win, p + i - hist, hist + k );
        c.pos = hist;
        c.end = hist + (uint32_t) k;
        CHECK( dfltcc_compress( &c ) == DC_DONE && c.pos == c.end );
    }
    dfltcc_put( out, &c.bitpos, dht.ll.code[ DFLTCC_EOB ], dht.ll.len[ DFLTCC_EOB ] );
    CHECK( c.bitpos <= size * 8 );
    CHECK( (out[0] & ((1 << sbb) - 1)) == (1 << sbb) - 1 );     /* bits before SBB */

    memset( &z, 0, sizeof( z ));
    inflateInit2( &z, -15 );
    inflatePrime( &z, sbb ? 8 - sbb : 0, sbb ? out[0] >> sbb : 0 );
    z.next_in  = out + !!sbb;  z.avail_in  = (uInt) ((c.bitpos + 7) / 8 - !!sbb);
    z.next_out = back;         z.avail_out = (uInt) n + 1;
    CHECK( inflate( &z, Z_FINISH ) == Z_STREAM_END && z.total_out == n && !memcmp( back, p, n ) && !z.avail_in );
    inflateEnd( &z );

    if (n == 100000 && table) CHECK( c.bitpos / 8 < n / 4 );    /* it does compress */
    free( out );  free( back );  free( win );
}

static void t_compress( void )
{
    int kind, table, sbb;
    for (kind = K_ONE; kind < K_LAST; kind++)
    {
        size_t n;
        uint8_t* p = make_data( kind, &n );
        for (table = 0; table < 2; table++)
        {
            for (sbb = 0; sbb < 8; sbb++) comp1( p, n, table, DFLTCC_CHUNK, sbb );
            comp1( p, n, table, 1000, 0 );
            comp1( p, n < 300 ? n : 300, table, 1, 0 );
        }
        free( p );
    }
}

/* Table without some codes: literals instead of strings, then an error */
static void t_missing( void )
{
    static const uint8_t src[] = "abcabcabcabcd";
    uint8_t out[ 100 ];
    DFLTCC_DHT dht;
    DFLTCC_CMPR c;

    memset( &dht, 0, sizeof( dht ));
    dht.ll.len['a'] = dht.ll.len['b'] = dht.ll.len['c'] = dht.ll.len[ DFLTCC_EOB ] = 2;
    dfltcc_huff_build( &dht.ll,   DFLTCC_NLL   );
    dfltcc_huff_build( &dht.dist, DFLTCC_NDIST );
    memset( &c, 0, sizeof( c ));
    c.win = src;  c.end = 13;  c.out = out;  c.cap = 800;  c.dht = &dht;  c.lz = &lz;
    CHECK( dfltcc_compress( &c ) == DC_ERROR && c.oesc == 0x31 && c.pos == 12 && c.bitpos == 24 );

    c.pos = 0;  c.bitpos = 0;  c.cap = 8;           /* stops when full  */
    CHECK( dfltcc_compress( &c ) == DC_NEEDOUT && c.pos == 4 && c.bitpos == 8 );
}

int main( void )
{
    t_compress();
    t_missing();
    t_gdht();
    t_checks();
    t_roundtrip();
    t_split();
    t_errors();
    t_len258();
    t_fuzz();
    printf( "all tests passed\n" );
    return 0;
}
