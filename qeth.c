/* QETH.C       (C) Copyright Jan Jaeger,   1999-2012                */
/*              (C) and others 2013-2021                             */
/*              OSA Express                                          */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

/* This module contains device handling functions for the            */
/* OSA Express emulated card                                         */
/*                                                                   */
/* This implementation is based on the S/390 Linux implementation    */
/*                                                                   */
/* Device module hdtqeth                                             */
/*                                                                   */
/* hercules.cnf:                                                     */
/* 0A00-0A02 QETH <optional parameters>                              */
/* Default parm:   iface /dev/net/tun                                */
/* Optional parms: ifname  <name of interface>                       */
/*                 hwaddr  <MAC address>                             */
/*                 ipaddr  <IPv4 address and prefix length>          */
/*                 netmask <IPv4 netmask>                            */
/*                 ipaddr6 <IPv6 address and prefix length>          */
/*                 mtu     <MTU>                                     */
/*                 chpid   <channel path id>                         */
/*                 debug                                             */
/*                                                                   */
/* When using a bridged configuration no parameters are required     */
/* on the QETH device statement.  The tap device will in that case   */
/* need to be  bridged to another virtual or real ethernet adapter.  */
/* e.g.                                                              */
/* 0A00.3 QETH                                                       */
/* The tap device will need to be bridged e.g.                       */
/* brctl addif <bridge> tap0                                         */
/*                                                                   */
/* When using a routed configuration the tap device needs to have    */
/* an IP address assigned in the same subnet as the guests virtual   */
/* eth adapter.                                                      */
/* e.g.                                                              */
/* 0A00.3 QETH ipaddr 192.168.10.1                                   */
/* where the guest can then use any other IP address in the          */
/* 192.168.10 range                                                  */
/*                                                                   */
/*                                                                   */
/* zLinux defines which three devices addresses are used for what    */
/* purpose depending on the distribution.                            */
/* Debian, in a file named, for example, config-ccw-0.0.0800, in the */
/* /etc/sysconfig/hardware directory, has the CCWGROUP_CHANS         */
/* statement. An example CCWGROUP_CHANS statement is:-               */
/*   CCWGROUP_CHANS=(0.0.0800 0.0.0801 0.0.0802)                     */
/* Similarly, Fedora, in a file named, for example,                  */
/* ifcfg-enccw0.0.0800, in the /etc/sysconfig/network-scripts        */
/* directory, has the SUBCHANNELS statement. An example SUBCHANNELS  */
/* statement is:-                                                    */
/*   SUBCHANNELS="0.0.0800,0.0.0801,0.0.0802"                        */
/* With the example SUBCHANNELS statement the first device address,  */
/* i.e. 800, would be used for the read device, the second device    */
/* address, i.e. 801, would be used for the write device, and the    */
/* third device address, i.e. 802, would be used for the data        */
/* device. However, if the SUBCHANNELS statement were specified as:- */
/*   SUBCHANNELS="0.0.0802,0.0.0800,0.0.0801"                        */
/* then device address 802 would be used for the read device, device */
/* address 800 would be used for the write device, and device        */
/* address 801 would be used for the data device.                    */
/* (It's not clear whether the group of device addresses even needs  */
/* to be consecutive?)                                               */
/*                                                                   */
/* z/VM defines which devices addresses are used for what purpose in */
/* the 'DEVICE and LINK Statements for OSD Devices' (see 'z/VM:      */
/* TCP/IP Planning and Customization'). A single device address      */
/* specifies the first of three consecutive virtual device numbers   */
/* to be grouped for the OSA-Express Adapter. TCP/IP uses the first  */
/* device address for the data device, the second device address for */
/* the read device, and the third device address for the write       */
/* device.                                                           */
/*                                                                   */
/* z/OS defines which devices addresses are used for what purpose in */
/* a VTAM 'Transport resource list major node' (a TRLE, see 'z/OS    */
/* Communication Server: SNA Resource Definition Guide'). One read   */
/* device address, one write device address, and up to 238 data      */
/* device addresses must be specified. The read device address must  */
/* be an even number, and the write device address must be an odd    */
/* number that is one greater than the read device address. Each     */
/* TCP/IP in the same logical partition instance that starts an      */
/* OSA-Express in QDIO mode is assigned one of the data device       */
/* addresses by VTAM. Each TCP/IP in the same logical partition      */
/* instance that starts an OSA-Express network traffic analyzer      */
/* (OSAENTA) trace is also assigned one of the DATAPATH channels by  */
/* VTAM. A sufficient number of data device addresses must be coded  */
/* for the number of concurrent instances that will be using an      */
/* OSA-Express port. For example, if you wanted three instances of   */
/* TCP/IP in the same logical partition, you could code the DATAPATH */
/* operand in the TRLE as follows:                                   */
/*   DATAPATH=(402,403,404), or DATAPATH=(402-404).                  */
/*                                                                   */
/* The OSA-Express Implementation Guide says:-                       */
/* - Any OSD, OSX, or OSM CHPID (QDIO mode) requires at least three  */
/* devices for each TCP/IP stack: read, write, and data path. For    */
/* z/OS, only the first TCP/IP stack requires three devices. Any     */
/* additional TCP/IP stack requires only one device (data path). If  */
/* you define both IPv4 and IPv6 with INTERFACE statements, z/OS     */
/* will use two data devices, one for each protocol.                 */
/* - If you plan to use the OSA-Express Network Traffic Analyzer,    */
/* you need one more data device, which is used to transmit the      */
/* captured trace data to TCP/IP.                                    */
/* - Any OSE CHPID requires two devices (read and write) for each    */
/* TCP/IP. SNA requires one device.                                  */
/*                                                                   */

#include "hstdinc.h"

DISABLE_GCC_UNUSED_FUNCTION_WARNING;

#include "hercules.h"
#include "devtype.h"
#include "chsc.h"
#include "mpc.h"
#include "tuntap.h"
#include "resolve.h"
#if defined( ENABLE_IPV6 ) && !defined( OPTION_W32_CTCI )
  #include <ifaddrs.h>
#endif
#include "ctcadpt.h"
#include "hercifc.h"
#include "qeth.h"

/* The data device state of a group member (see OSA_DDS in qeth.h)   */
#define DDS( _dev )  (&((OSA_GRP*)(_dev)->group->grp_data)->dds[(_dev)->member])
#include "opcode.h"
#include "inline.h"
#include "tuntap.h"


/*-------------------------------------------------------------------*/
/* QETH Debugging                                                    */
/*-------------------------------------------------------------------*/

//#define ENABLE_QETH_DEBUG   1   // 1:enable, 0:disable, #undef:default
#define QETH_PTT_TRACING        // #define to enable PTT debug tracing
#define QETH_DUMP_DATA          // #undef to suppress i/o buffers dump


/*-------------------------------------------------------------------*/
/* QETH Debugging                                                    */
/*-------------------------------------------------------------------*/

/* (enable debugging if needed/requested) */
#if (!defined(ENABLE_QETH_DEBUG) && defined(DEBUG)) ||  \
    ( defined(ENABLE_QETH_DEBUG) && ENABLE_QETH_DEBUG)
  #define QETH_DEBUG
#endif

/* (activate debugging if debugging is enabled) */
#if defined(QETH_DEBUG)
  #define  ENABLE_TRACING_STMTS   1     // (Fish: DEBUGGING)
  #include "dbgtrace.h"                 // (Fish: DEBUGGING)
  #define  NO_QETH_OPTIMIZE             // (Fish: DEBUGGING) (MSVC only)
  #define  QETH_PTT_TRACING             // (Fish: DEBUG speed/debugging)
#endif

/* (disable optimizations if debugging) */
#if defined( _MSVC_ ) && defined( NO_QETH_OPTIMIZE )
  #pragma optimize( "", off )           // disable optimizations for reliable breakpoints
#endif

/* (QETH speed/performance/debugging) */
#if defined( QETH_PTT_TRACING )
  #define PTT_QETH_TRACE(   _string, _tr1, _tr2, _tr3 ) \
          PTT( PTT_CL_QETH, _string, _tr1, _tr2, _tr3 )
#else
  #define PTT_QETH_TRACE(...)   // (do nothing)
#endif

/* DBGTRC statements controlled by dev stmt "debug" option */
static void dbgtrc( const char* file, int line, const char* func,
                    DEVBLK* dev, char* fmt, ... )
{
  DEVGRP *devgrp = dev->group;
  if (devgrp)
  {
    OSA_GRP* grp = devgrp->grp_data;
    if (grp && grp->debugmask)
    {
      char buf[256] = "";
      va_list   vargs;
      va_start( vargs, fmt );
      vsnprintf( buf, sizeof(buf), fmt, vargs );
      va_end( vargs );

      // HHC03991D "%1d:%04X %s: %s"
      fwritemsg( file, line, func, WRMSG_NORMAL, stdout,
        "HHC03991D " HHC03991 "\n", LCSS_DEVNUM, dev->typname, buf );
    }
  }
}
#define DBGTRC( ... ) dbgtrc( __FILE__, __LINE__, __FUNCTION__, ## __VA_ARGS__ )

/* (trace I/O data buffers if debugging) */
#if defined( QETH_DUMP_DATA )
  #define MPC_DUMP_DATA(_str,_adr,_len,_dir)  \
    net_data_trace( dev, _adr, _len, _dir, 'D', _str, 0 );
#else
  #define MPC_DUMP_DATA(...)    // (do nothing)
#endif

/* DBGUPD statements controlled by "debugupdown" option */
static void dbgupd( const char* file, int line, const char* func,
                    DEVBLK* dev, int what, void* adr, int len, BYTE dir, char* fmt, ... )
{
  DEVGRP *devgrp = dev->group;
  if (devgrp)
  {
    OSA_GRP* grp = devgrp->grp_data;
    if (grp && (grp->debugmask & DBGQETHUPDOWN))
    {
      char buf[256] = "";
      va_list   vargs;
      va_start( vargs, fmt );
      vsnprintf( buf, sizeof(buf), fmt, vargs );
      va_end( vargs );

      // HHC03991D "%1d:%04X %s: %s"
      fwritemsg( file, line, func, WRMSG_NORMAL, stdout,
        "HHC03991D " HHC03991 "\n", LCSS_DEVNUM, dev->typname, buf );
      if (what == 3) {
        mpc_display_osa_iear( dev, adr, dir, len );
      } else if (what == 2) {
        mpc_display_osa_iea( dev, adr, dir, len );
      } else if (what == 1) {
        mpc_display_osa_th_etc( dev, adr, dir, 0 );
      } else {
        mpc_display_stuff( dev, "", adr, len, dir );
      }
    }
  }
}
#define DBGUPD( ... ) dbgupd( __FILE__, __LINE__, __FUNCTION__, ## __VA_ARGS__ )

/*-------------------------------------------------------------------*/
/* Hercules Dynamic Loader (HDL)                                     */
/*-------------------------------------------------------------------*/
#if defined( WIN32 ) && !defined( _MSVC_ ) && !defined( HDL_USE_LIBTOOL )
  SYSBLK *psysblk;
  #define sysblk (*psysblk)
#endif


/*-------------------------------------------------------------------*/
/* Helper functions, entirely internal to qeth.c                     */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_cm_enable( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_cm_setup( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_cm_takedown( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_cm_disable( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static int      process_ulp_enable_extract( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_ulp_enable( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_ulp_setup( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_dm_act( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_ulp_takedown( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* process_ulp_disable( DEVBLK*, MPC_TH*, MPC_RRH*, MPC_PUK* );
static OSA_BHR* alloc_buffer( DEVBLK*, int );
static void     add_buffer_to_chain( OSA_BAN*, OSA_BHR* );
static OSA_BHR* remove_buffer_from_chain( OSA_BAN* );
static void     remove_and_free_any_buffers_on_chain( OSA_BAN* );
static void     signal_idx_event( OSA_GRP* );
static void     InitMACAddr( DEVBLK* dev, OSA_GRP* grp );
static void     InitMTU    ( DEVBLK* dev, OSA_GRP* grp );
static int      netmask2prefix( char* ttnetmask, char** ttpfxlen  );
static int      prefix2netmask( char* ttpfxlen,  char** ttnetmask );
static U32      makepfxmask4( char* ttpfxlen );
static void     makepfxmask6( char* ttpfxlen6, BYTE* pfxmask6 );
static void     qeth_init_queues(DEVBLK *dev);
static void     qeth_init_queue(DEVBLK *dev, int output);
#if defined( ENABLE_IPV6 )
static void     process_l3_icmpv6_packet(DEVBLK*, OSA_GRP*, IP6FRM*, int);
static void     calculate_icmpv6_checksum(IP6FRM*, BYTE*, int);
static BYTE*    locate_icmpv6(IP6FRM*, int, int*);
#if !defined( OPTION_W32_CTCI )
  #define QETH_IPV6_RA      /* The OSA sends IPv6 Router Advertisements  */
static void     qeth_ra_timer(DEVBLK*, OSA_GRP*);
#endif
#if defined( HAVE_NET_IF_UTUN_H )
static int      is_ndp_or_mld(BYTE*, int);
#endif
#endif

/*-------------------------------------------------------------------*/
/* Configuration Data Constants                                      */
/*-------------------------------------------------------------------*/
static const NED  osa_device_ned[]  = {OSA_DEVICE_NED};
static const NED  osa_ctlunit_ned[] = {OSA_CTLUNIT_NED};
static const NED  osa_token_ned[]   = {OSA_TOKEN_NED};
static const NEQ  osa_general_neq[] = {OSA_GENERAL_NEQ};

static NED configuration_data[4]; // (initialized by HDL_DEPENDENCY_SECTION)

static const ND  osa_nd[] = {OSA_ND};
static const NQ  osa_nq[] = {OSA_NQ};

static ND node_data[2]; // (initialized by HDL_DEPENDENCY_SECTION)

#define SII_SIZE    sizeof(U32)

static const BYTE sense_id_bytes[] =
{
    0xFF,                               /* Always 0xFF               */
    OSA_SNSID_1731_01,                  /* Control Unit type/model   */
    OSA_SNSID_1732_01,                  /* I/O Device   type/model   */
    0x00,                               /* Always 0x00               */
    OSA_RCD_CIW,                        /* Read Config. Data CIW     */
    OSA_SII_CIW,                        /* Set Interface Id. CIW     */
    OSA_RNI_CIW,                        /* Read Node Identifier CIW  */
    OSA_EQ_CIW,                         /* Establish Queues CIW      */
    OSA_AQ_CIW                          /* Activate Queues CIW       */
};


static BYTE qeth_immed_commands [256] =
{
/* 0 1 2 3 4 5 6 7 8 9 A B C D E F */
   0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0, /* 00 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1, /* 10 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 20 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 30 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 40 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 50 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 60 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 70 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 80 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* 90 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* A0 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* B0 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* C0 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* D0 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, /* E0 */
   0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0  /* F0 */
};


/*-------------------------------------------------------------------*/
/* Tokens                                                            */
/*-------------------------------------------------------------------*/
static  LOCK  TokenLock;
static  int   TokenLockInitialized = FALSE;
static  U32   uTokenIssuerRm       = 0xD8C51001;
static  U32   uTokenCmFilter       = 0xD8C51002;
static  U32   uTokenCmConnection   = 0xD8C51003;
static  U32   uTokenUlpFilter      = 0xD8C51004;
static  U32   uTokenUlpConnection  = 0xD8C51005;

#define       INCREMENT_TOKEN        0x00000010


/*-------------------------------------------------------------------*/
/* Internal socket pipe signals used to request something            */
/*-------------------------------------------------------------------*/
#define QDSIG_RESET     0       /* Used to reset signal flag         */
#define QDSIG_HALT      1       /* Halt Device signalling            */
#define QDSIG_SYNC      2       /* SIGA Synchronize                  */
#define QDSIG_READ      3       /* SIGA Initiate Input               */
#define QDSIG_RDMULT    4       /* SIGA Initiate Input Multiple      */
#define QDSIG_WRIT      5       /* SIGA Initiate Output              */
#define QDSIG_WRMULT    6       /* SIGA Initiate Output Multiple     */
#define QDSIG_WAKEUP    7       /* Wakeup signalling                 */

static const char* qsig2str( BYTE sig ) {
    static const char* sigstr[] = {
    /*0*/ "QDSIG_RESET",
    /*1*/ "QDSIG_HALT",
    /*2*/ "QDSIG_SYNC",
    /*3*/ "QDSIG_READ",
    /*4*/ "QDSIG_RDMULT",
    /*5*/ "QDSIG_WRIT",
    /*6*/ "QDSIG_WRMULT",
    /*7*/ "QDSIG_WAKEUP",
    }; static char buf[16];
    if (sig < _countof( sigstr ))
        return sigstr[ sig ];
    MSGBUF(buf,"QDSIG_0x%02X",sig);
    return buf;
}


/*-------------------------------------------------------------------*/
/* The following is the original macro comment - kept for historical */
/* value                                                             */
/*-------------------------------------------------------------------*/
/* STORCHK macro: check storage access & update ref & change bits.   */
/* Returns 0 if successful or CSW_PROGC or CSW_PROTC if error.       */
/* Storage key ref & change bits are only updated if successful.     */
/*-------------------------------------------------------------------*/

/* Make the macro unto an inline function - same perf, less arcane.  */
/* NOTE : This should probably go into qdio.h */
static inline int qeth_storage_access_check(U64 addr, size_t len,int key,int acc, DEVBLK *dev)
{
  if(addr+len>dev->mainlim)
  {
    DBGTRC(dev,"Address %llx above main storage",addr);
    return CSW_PROGC;  /* Outside storage */
  }
  if(dev->orb.flag5 & ORB5_A)     /* Address limit checking enabled ?*/
  {
    if(dev->pmcw.flag5 & PMCW5_LM_LOW)  /* Low address defined ? */
    {
      if(addr<sysblk.addrlimval)
      {
        DBGTRC(dev,"Address %llx below limit of %llx",addr,sysblk.addrlimval);
        return CSW_PROGC;
      }
    }
    if(dev->pmcw.flag5 & PMCW5_LM_HIGH) /* High address defined ? */
    {
      if((addr+len)>sysblk.addrlimval)
      {
        DBGTRC(dev,"Address %llx above limit of %llx",addr+len,sysblk.addrlimval);
        return CSW_PROGC;
      }
    }
  }
  /* key 0 always right */
  if(key==0) return 0;

  /* This may not be described anywhere - and could be wrong  */
  /* But apparently z/VM TC/IP expects Key 14 to allow access to all */
  /* including storage frames with key 0.... */
  /* and apparently z/OS TCP/IP expects Key 6 to allow access to all */
  /* including storage frames with key 0.... */
  if((key & 0Xf0)==0xe0) return 0; /* Special case for key 14 ? */
  if((key & 0Xf0)==0x60) return 0; /* Special case for key 6 ? */

  /* Key match check if keys match we're good */
  if((ARCH_DEP( get_dev_4K_storage_key )( dev, addr ) & STORKEY_KEY) == key) return 0;

  /* Ok for fetch (i.e. ref) when key mismatches */
  /* (as long as not fetch-protected) */
  if(!((ARCH_DEP( get_dev_4K_storage_key )( dev, addr )) & STORKEY_FETCH) && acc==STORKEY_REF) return 0;

  /* Ok for write (i.e. chg) or fetch (i.e. ref) when write allowed even on key mismatch */
  /* (i.e. when storage already changed we presume writes are allowed?) */
  if(((ARCH_DEP( get_dev_4K_storage_key )( dev, addr )) & STORKEY_CHANGE)) return 0;
  DBGTRC(dev,"Key mismatch protection exception : requested key : %x, storage key : %x access type %x",key,ARCH_DEP( get_dev_4K_storage_key )( dev, addr ),acc);

  return CSW_PROTC;
}

/* The following function updates the storage key on access */
static inline int qeth_storage_access_check_and_update(U64 addr, size_t len,int key,int acc, DEVBLK *dev)
{
  int rc;
  rc=qeth_storage_access_check(addr,len,key,acc,dev);
  if(rc==0)
  {
    /* Update the REF/CHANGE flag in the storage key */
    ARCH_DEP( or_dev_4K_storage_key )( dev, addr, (acc & (STORKEY_REF | STORKEY_CHANGE)) );
  }
  return rc;
}

/* Macro wrapper */
#define STORCHK(_addr,_len,_key,_acc,_dev) qeth_storage_access_check_and_update(_addr,_len,_key,_acc,_dev)

#if defined( _FEATURE_QDIO_THININT )
/*-------------------------------------------------------------------*/
/* Set Adapter Local Summary Indicator bits                          */
/*-------------------------------------------------------------------*/
static inline void set_alsi( DEVBLK* dev, BYTE bits )
{
    if (dev->qdio.alsi)
    {
        BYTE* alsi = dev->mainstor + dev->qdio.alsi;

        obtain_lock( &sysblk.mainlock );
        {
            *alsi |= bits;
            ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.alsi, (STORKEY_REF | STORKEY_CHANGE) );
        }
        release_lock( &sysblk.mainlock );
    }
}

#define SET_ALSI(_dev,_bits)    set_alsi((_dev),(_bits))


/*-------------------------------------------------------------------*/
/* Set Device State Change Indicator bits                            */
/*-------------------------------------------------------------------*/
static inline void set_dsci( DEVBLK* dev, BYTE bits )
{
    if (dev->qdio.dsci)
    {
        BYTE* dsci = dev->mainstor + dev->qdio.dsci;
        BYTE* alsi = dev->mainstor + dev->qdio.alsi;

        obtain_lock( &sysblk.mainlock );
        {
            *dsci |= bits;
            ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.dsci, (STORKEY_REF | STORKEY_CHANGE) );

            *alsi |= bits;
            ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.alsi, (STORKEY_REF | STORKEY_CHANGE) );
        }
        release_lock( &sysblk.mainlock );
    }
}
#define SET_DSCI(_dev,_bits)    set_dsci((_dev),(_bits))

#else /* !defined( _FEATURE_QDIO_THININT ) */

#define SET_ALSI(_dev,_bits)    /* (do nothing) */
#define SET_DSCI(_dev,_bits)    /* (do nothing) */

#endif /* defined( _FEATURE_QDIO_THININT ) */


/*-------------------------------------------------------------------*/
/* Register local MAC address                                        */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*   -1  The table is full                                           */
/*    0  The MAC address was added to the table                      */
/*    1  The MAC address was already in the table                    */
static int register_mac(OSA_GRP *grp, DEVBLK* dev, BYTE *mac, int type)
{
int i;
char charmac[24];

    /* Check whether the MAC address is already registered. */
    for (i = 0; i < OSA_MAXMAC; i++)
    {
        if (grp->mac[i].type &&
            memcmp(grp->mac[i].addr, mac, IFHWADDRLEN) == 0)
        {
            return 1;
        }
    }
    /* Register the previously unknown MAC address. */
    for (i = 0; i < OSA_MAXMAC; i++)
    {
        if (!grp->mac[i].type)
        {
            memcpy(grp->mac[i].addr, mac, IFHWADDRLEN);
            grp->mac[i].type = type;
            MSGBUF( charmac,
                      "%02x:%02x:%02x:%02x:%02x:%02x",
                      mac[0], mac[1], mac[2], mac[3], mac[4], mac[5] );
            // HHC03801 "%1d:%04X %s: %s: Register guest MAC address %s"
            WRMSG(HHC03801, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                      charmac );
            return 0;
        }
    }
    /* Oh dear, the MAC address table is full. */
    MSGBUF( charmac,
              "%02x:%02x:%02x:%02x:%02x:%02x",
              mac[0], mac[1], mac[2], mac[3], mac[4], mac[5] );
    // HHC03802 "%1d:%04X %s: %s: Cannot register guest MAC address %s"
    WRMSG(HHC03802, "E", LCSS_DEVNUM, dev->typname, grp->ttifname,
              charmac );
    return -1;
}

/*-------------------------------------------------------------------*/
/* Unregister local MAC address                                      */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*    0  The MAC address was removed from the table                  */
/*    1  The MAC address was not in the table                        */
static int unregister_mac(OSA_GRP *grp, DEVBLK* dev, BYTE *mac, int type, BYTE warnmsg )
{
int i;
char charmac[24];
UNREFERENCED(type);
    /* Check whether the MAC address is registered. */
    for (i = 0; i < OSA_MAXMAC; i++)
    {
        if (grp->mac[i].type &&
            memcmp(grp->mac[i].addr, mac, IFHWADDRLEN) == 0)
        {
            grp->mac[i].type = MAC_TYPE_NONE;
            memset(grp->mac[i].addr, 0, IFHWADDRLEN);
            MSGBUF( charmac,
                      "%02x:%02x:%02x:%02x:%02x:%02x",
                      mac[0], mac[1], mac[2], mac[3], mac[4], mac[5] );
            // HHC03803 "%1d:%04X %s: %s: Unregistered guest MAC address %s"
            WRMSG(HHC03803, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                      charmac );
            return 0;
        }
    }
    /* Oh dear, the MAC address wasn't registered. */
    if (warnmsg)
    {
        MSGBUF( charmac,
                  "%02x:%02x:%02x:%02x:%02x:%02x",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5] );
        // HHC03804 "%1d:%04X %s: %s: Cannot unregister guest MAC address %s"
        WRMSG(HHC03804, "W", LCSS_DEVNUM, dev->typname, grp->ttifname,
                  charmac );
    }
    return 1;
}

/*-------------------------------------------------------------------*/
/* Unregister all local MAC address                                  */
/*-------------------------------------------------------------------*/
/* The returned value is:-                                           */
/*    0  All MAC addresses were removed from the table               */
static int unregister_all_mac(OSA_GRP *grp)
{
int i;
    for(i = 0; i < OSA_MAXMAC; i++)
    {
        grp->mac[i].type = MAC_TYPE_NONE;
        memset(grp->mac[i].addr, 0, IFHWADDRLEN);
    }
    return MAC_TYPE_NONE;
}

/*-------------------------------------------------------------------*/
/* Validate MAC address and return MAC type                          */
/* In promiscuous mode, all frames are accepted                      */
/* a Broadcast frame is always valid (unless we do not seek broadcast*/
/*  frames                                                           */
/*-------------------------------------------------------------------*/
static int validate_mac(BYTE *mac, int type, OSA_GRP *grp)
{
int i;  /* Utility variable */

    /* Always accept broadcast frames */
    /* Search for all FFs             */

    for(i=0;i<IFHWADDRLEN;i++)
    {
       if(mac[i]!=0xff) break;
    }
    /* If we reached end of MAC address, all FF then it is a broadcast */
    /* Return it is a broadcast unless broadcast isn't sought for      */
    /* unless the interface is in promiscuous mode                     */

    if(i==(IFHWADDRLEN)) return (MAC_TYPE_BRDCST & type) | grp->promisc;

    /* Find a matching MAC (Unicast or Multicast) */
    for(i = 0; i < OSA_MAXMAC; i++)
    {
        /* Find a type matching the search mask with a matching MAC addr */
        if((grp->mac[i].type & type) && !memcmp(grp->mac[i].addr,mac,IFHWADDRLEN))
            return grp->mac[i].type | grp->promisc;
    }

    /* Not match found - but accept it if the interface is in promiscuous mode */
    /* Otherwise, ignore the frame                                             */

    return grp->promisc;
}


#if defined( OPTION_W32_CTCI )
/*-------------------------------------------------------------------*/
/*         Check if CTCI-WIN supports multiple IP addresses          */
/*-------------------------------------------------------------------*/
static bool tt32_multiple_ip_support()
{
    static bool didthis = false;       // (only need to do this once)
    static bool multiple_ip_support;   // (boolean we're determining)

    if (!didthis)
    {
        int major, inter, minor, build;
        tt32_version_numbers( &major, &inter, &minor, &build );
        // CTCI-WIN v3.7 or greater?
        multiple_ip_support = (((major * 100) + inter) >= 307);
        didthis = true;
    }
    return multiple_ip_support;
}
#endif


/* The TUN (Linux) or utun (macOS) is a point-to-point link, whose    */
/* IPv4 destination is one of the guest's addresses (see below).      */
#if defined( HAVE_NET_IF_UTUN_H ) || \
    (!defined( OPTION_W32_CTCI ) && defined( OPTION_TUNTAP_DELADD_ROUTES ))
  #define QETH_TUN_PEER4
#endif

/* With the 'proxy' option the host publishes the guest's addresses   */
/* on its LAN interface (proxy ARP, and on Linux proxy NDP too), so   */
/* the guest can use addresses from the LAN's own subnets.            */
#if defined( QETH_TUN_PEER4 ) && defined( HERC_TUN_PROXY )
  #define QETH_TUN_PROXY
#endif

#if defined( QETH_TUN_PROXY )
static void tun_proxy_term( void* arg );

/* Publish (or withdraw) a guest address on the host's LAN interface  */
static void tun_proxy( OSA_GRP* grp, int af, BYTE* addr, int add )
{
    /* Nothing is published if the TUN couldn't be created: the host */
    /* would draw the guest's traffic from the LAN into nowhere.      */
    if (!grp->ttproxy || !grp->ttifname[0])
        return;
    /* At shutdown hercifc is stopped before the devices are closed,  */
    /* so the published addresses are withdrawn by a shutdown routine */
    /* of their own, called first (hdl_addshut keeps one per group).  */
    if (add)
        hdl_addshut( "qeth_proxy_term", tun_proxy_term, grp );
    TUNTAP_SetProxy( grp->ttproxy, af, addr, add );
}
#endif

#if defined( QETH_TUN_PEER4 )
/*-------------------------------------------------------------------*/
/* Point the TUN's host IPv4 address at a guest IPv4 address         */
/*-------------------------------------------------------------------*/
/* One guest address is the TUN's point-to-point destination (the    */
/* peer): the first one registered. Setting the destination again    */
/* would replace it, leaving the earlier address unreachable from the */
/* host, so each further guest address (a VIPA, another HOME address) */
/* gets a host route of its own into the TUN instead. When the guest  */
/* deletes the peer, another of its addresses takes its place.        */
/* Layer 3 TUN/utun only: not with tap.                               */

/* Is a guest IPv4 address one the host routes through the TUN?      */
static int tun_routable4( const BYTE* ipaddr4 )
{
    if (ipaddr4[0] == 0)                        /* 0.0.0.0/8          */
        return 0;
    if (ipaddr4[0] >= 224)                      /* multicast and up   */
        return 0;
    return 1;
}

/* Does a guest IPv4 address need a host route of its own?           */
static int tun_needs_route4( OSA_GRP* grp, const BYTE* ipaddr4 )
{
    if (!tun_routable4( ipaddr4 ))
        return 0;
    if (grp->tunpeer4set && memcmp( grp->tunpeer4, ipaddr4, 4 ) == 0)
        return 0;                       /* (the peer)                  */
    if (memcmp( ipaddr4, grp->confipaddr4, 4 ) == 0)
        return 0;                       /* (the host's own address)    */
    return 1;
}

/* Is a guest IPv4 address (still) in the table?                     */
static int tun_registered4( OSA_GRP* grp, const BYTE* ipaddr4 )
{
    int i;
    for (i = 0; i < OSA_MAXIPV4; i++)
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE
            && memcmp( grp->ipaddr4[i].addr, ipaddr4, 4 ) == 0)
            return 1;
    return 0;
}

/* Add or delete a host route for a guest IPv4 address               */
static void tun_route4( OSA_GRP* grp, BYTE* ipaddr4, int add )
{
#if defined( HAVE_NET_IF_UTUN_H )
    TUNTAP_SetRoute( grp->ttifname, ipaddr4, 32, add );
#else
    char charip4[48];
    hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
    if (add)
        TUNTAP_AddRoute( grp->ttifname, charip4, "255.255.255.255",
                         NULL, RTF_UP | RTF_HOST );
    else
        TUNTAP_DelRoute( grp->ttifname, charip4, "255.255.255.255",
                         NULL, RTF_HOST );
#endif
}

/* Make a guest IPv4 address the TUN's peer                          */
static void tun_make_peer4( OSA_GRP* grp, BYTE* ipaddr4 )
{
    BYTE oldpeer[4];
    int  hadpeer = grp->tunpeer4set;
    char charip4[48];

    memcpy( oldpeer, grp->tunpeer4, 4 );

    hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
#if defined( HAVE_NET_IF_UTUN_H )
    if (TUNTAP_SetPt2PtAddr( grp->ttifname, grp->ttipaddr, charip4 ) != 0)
        return;
#else
    if (TUNTAP_SetDestAddr( grp->ttifname, charip4 ) != 0)
        return;
#endif
    memcpy( grp->tunpeer4, ipaddr4, 4 );
    grp->tunpeer4set = 1;

    /* The former peer, if the guest still has it, needs a host route */
    if (hadpeer && tun_registered4( grp, oldpeer )
        && tun_needs_route4( grp, oldpeer ))
        tun_route4( grp, oldpeer, 1 );
}

/* A guest IPv4 address was registered                               */
static void tun_register4( OSA_GRP* grp, BYTE* ipaddr4 )
{
    if (grp->l2tap || !grp->ttipaddr || !tun_routable4( ipaddr4 )
        || memcmp( ipaddr4, grp->confipaddr4, 4 ) == 0)
        return;
#if defined( QETH_TUN_PROXY )
    tun_proxy( grp, AF_INET, ipaddr4, 1 );
#endif
    if (!grp->tunpeer4set)
        tun_make_peer4( grp, ipaddr4 );
    else if (tun_needs_route4( grp, ipaddr4 ))
        tun_route4( grp, ipaddr4, 1 );
}

/* A guest IPv4 address was unregistered (and is no longer in the    */
/* table): remove its host route, or if it was the peer, let another */
/* of the guest's addresses take its place.                          */
static void tun_unregister4( OSA_GRP* grp, BYTE* ipaddr4 )
{
    int i;

    if (grp->l2tap || !grp->ttipaddr || !tun_routable4( ipaddr4 ))
        return;
#if defined( QETH_TUN_PROXY )
    if (memcmp( ipaddr4, grp->confipaddr4, 4 ) != 0)
        tun_proxy( grp, AF_INET, ipaddr4, 0 );
#endif
    if (!grp->tunpeer4set || memcmp( grp->tunpeer4, ipaddr4, 4 ) != 0)
    {
        if (tun_needs_route4( grp, ipaddr4 ))
            tun_route4( grp, ipaddr4, 0 );
        return;
    }
    grp->tunpeer4set = 0;
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE
            && tun_needs_route4( grp, grp->ipaddr4[i].addr ))
        {
            /* There's one route per destination: its own host route */
            /* has to go before it can become the peer.              */
            tun_route4( grp, grp->ipaddr4[i].addr, 0 );
            tun_make_peer4( grp, grp->ipaddr4[i].addr );
            return;
        }
    }
    /* No other address: the TUN keeps the old destination, which    */
    /* does no harm, as packets for it are no longer passed on.       */
}

/* All guest IPv4 addresses are about to be unregistered: remove     */
/* their host routes, so that they don't linger (or clash) when the   */
/* guest comes back while the TUN is still there.                     */
static void tun_unregister_all4( OSA_GRP* grp )
{
    int i;

    if (grp->l2tap || !grp->ttipaddr)
        return;
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type != IPV4_TYPE_INUSE)
            continue;
#if defined( QETH_TUN_PROXY )
        if (tun_routable4( grp->ipaddr4[i].addr )
            && memcmp( grp->ipaddr4[i].addr, grp->confipaddr4, 4 ) != 0)
            tun_proxy( grp, AF_INET, grp->ipaddr4[i].addr, 0 );
#endif
        if (tun_needs_route4( grp, grp->ipaddr4[i].addr ))
            tun_route4( grp, grp->ipaddr4[i].addr, 0 );
    }
    grp->tunpeer4set = 0;
}
#endif // defined( QETH_TUN_PEER4 )

/*-------------------------------------------------------------------*/
/* Register local IPv4 address                                       */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*   -1  The table is full                                           */
/*    0  The IPv4 address was added to the table                     */
/*    1  The IPv4 address was already in the table                   */
static int register_ipv4(OSA_GRP* grp, DEVBLK* dev, BYTE *ipaddr4)
{
int i;
char charip4[48];
    /* Check whether the IPv4 address is already registered. */
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE &&
            memcmp(grp->ipaddr4[i].addr, ipaddr4, 4) == 0)
        {
            return 1;
        }
    }
    /* Register the previously unknown IPv4 address. */
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type == IPV4_TYPE_NONE)
        {
#if defined( OPTION_W32_CTCI )
            if (tt32_multiple_ip_support())
            {
                if (TT32_AddIPAddr( grp->ttfd, ipaddr4 ) < 0)
                    break; // (fail)
            }
#endif
            memcpy(grp->ipaddr4[i].addr, ipaddr4, 4);
            grp->ipaddr4[i].type = IPV4_TYPE_INUSE;
            hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
            // HHC03805 "%1d:%04X %s: %s: Registered guest IP address %s"
            WRMSG(HHC03805, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                    charip4 );

#if defined( QETH_TUN_PEER4 )
            /* The address is registered even if the TUN can't be       */
            /* configured (the reason has already been reported), so    */
            /* don't let that look like a full table to the caller.     */
            tun_register4( grp, ipaddr4 );
#endif

            return 0;
        }
    }
    /* Oh dear, the table of IPv4 addresses is full. */
    hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
    // HHC03806 "%1d:%04X %s: %s: Cannot register guest IP address %s"
    WRMSG(HHC03806, "E", LCSS_DEVNUM, dev->typname, grp->ttifname,
            charip4 );
    return -1;
}

/*-------------------------------------------------------------------*/
/* Unregister local IPv4 address                                     */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*    0  The IPv4 address was removed from the table                 */
/*    1  The IPv4 address was not in the table                       */
static int unregister_ipv4(OSA_GRP* grp, DEVBLK* dev, BYTE *ipaddr4)
{
int i;
char charip4[48];
    /* Check whether the IPv4 address is registered. */
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE &&
            memcmp(grp->ipaddr4[i].addr, ipaddr4, 4) == 0)
        {
#if defined( OPTION_W32_CTCI )
            if (tt32_multiple_ip_support())
            {
                if (TT32_DelIPAddr( grp->ttfd, ipaddr4 ) < 0)
                    break; // (fail)
            }
#endif
            grp->ipaddr4[i].type = IPV4_TYPE_NONE;
            memset(grp->ipaddr4[i].addr, 0, 4);
#if defined( QETH_TUN_PEER4 )
            tun_unregister4( grp, ipaddr4 );
#endif
            hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
            // HHC03807 "%1d:%04X %s: s: Unregister guest IP address %s"
            WRMSG(HHC03807, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                    charip4 );
            return 0;
        }
    }
    /* Oh dear, the IPv4 address wasn't registered. */
    hinet_ntop( AF_INET, ipaddr4, charip4, sizeof(charip4) );
    // HHC03808 "%1d:%04X %s: s: Cannot unregister guest IP address %s"
    WRMSG(HHC03808, "W", LCSS_DEVNUM, dev->typname, grp->ttifname,
          charip4 );
    return 1;
}

/*-------------------------------------------------------------------*/
/* Unregister all local IPv4 addresses                               */
/*-------------------------------------------------------------------*/
/* The returned value is:-                                           */
/*    0  All IPv4 addresses were removed from the table              */
static int unregister_all_ipv4(OSA_GRP* grp)
{
int i;
#if defined( QETH_TUN_PEER4 )
    tun_unregister_all4( grp );
#endif
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        grp->ipaddr4[i].type = IPV4_TYPE_NONE;
        memset(grp->ipaddr4[i].addr, 0, 4);
    }
    return 0;
}


#if defined( HERC_TUN_ROUTE6 )
/*-------------------------------------------------------------------*/
/* Route a guest's IPv6 addresses into the TUN or utun              */
/*-------------------------------------------------------------------*/
/* The host's (ipaddr6) address is assigned to the TUN or utun       */
/* without a destination: macOS won't change a utun's IPv6           */
/* destination once set, so a point-to-point peer couldn't follow    */
/* the guest's addresses. Instead, if ipaddr6 has a prefix length    */
/* below 128 the whole prefix is routed into the interface when it   */
/* is created (Linux does that for a TUN by itself), and each guest  */
/* global unicast address outside that prefix (a VIPA, another HOME  */
/* address) gets a host route of its own while the guest has it.    */
/* Link-local and multicast addresses are skipped, as they are       */
/* reached over the link itself. Layer 3 only: not with tap.         */

/* Is a guest IPv6 address one the host routes through the TUN?      */
static int tun_routable6( const BYTE* ipaddr6 )
{
    static const BYTE unspecified[16] = {0};

    if (ipaddr6[0] == 0xFF)                                 /* ff00::/8   */
        return 0;
    if (ipaddr6[0] == 0xFE && (ipaddr6[1] & 0xC0) == 0x80)  /* fe80::/10  */
        return 0;
    if (memcmp( ipaddr6, unspecified, 16 ) == 0)            /* ::         */
        return 0;
    return 1;
}

/* The ipaddr6 prefix length, 128 if none was given                   */
static int tun_pfxlen6( OSA_GRP* grp )
{
    int pfxlen = grp->ttpfxlen6 ? atoi( grp->ttpfxlen6 ) : 128;
    return (pfxlen >= 1 && pfxlen <= 128) ? pfxlen : 128;
}

/* Is a guest IPv6 address within the ipaddr6 prefix?                */
static int tun_in_prefix6( OSA_GRP* grp, const BYTE* ipaddr6 )
{
    int pfxlen = tun_pfxlen6( grp );
    int i;

    if (pfxlen >= 128)
        return 0;
    for (i = 0; i < 16; i++)
    {
        int  bits = pfxlen - i*8;
        BYTE mask = bits >= 8 ? 0xFF :
                    bits <= 0 ? 0x00 : (BYTE)(0xFF << (8 - bits));
        if ((ipaddr6[i] ^ grp->confipaddr6[i]) & mask)
            return 0;
    }
    return 1;
}

/* Does a guest IPv6 address need a host route of its own?           */
static int tun_needs_route6( OSA_GRP* grp, const BYTE* ipaddr6 )
{
    if (grp->l2tap || !grp->ttipaddr6 || !tun_routable6( ipaddr6 ))
        return 0;
    if (memcmp( ipaddr6, grp->confipaddr6, 16 ) == 0)
        return 0;                       /* (the host's own address)    */
    if (tun_in_prefix6( grp, ipaddr6 ))
        return 0;                       /* (the prefix route covers it) */
    return 1;
}

/* Proxy NDP: Linux only. macOS can't publish an IPv6 address that is */
/* routed into a utun ('ndp -s ... proxy' refuses it, and routing it   */
/* after publishing it replaces the published entry).                  */
#if defined( QETH_TUN_PROXY ) && !defined( HAVE_NET_IF_UTUN_H )
  #define QETH_TUN_PROXY6

/* Is a guest IPv6 address published on the host's LAN interface?    */
static int tun_proxies6( OSA_GRP* grp, const BYTE* ipaddr6 )
{
    return grp->ttproxy && !grp->l2tap && grp->ttipaddr6
        && tun_routable6( ipaddr6 )
        && memcmp( ipaddr6, grp->confipaddr6, 16 ) != 0;
}
#endif

/* A guest IPv6 address was registered                               */
static void tun_register6( OSA_GRP* grp, BYTE* ipaddr6, char* charip6 )
{
    /* Both ends of the link can't have the same address: the host  */
    /* would keep packets for it, and the guest would drop every    */
    /* packet from the host as having its own source address.       */
    if (grp->ttipaddr6 && memcmp( ipaddr6, grp->confipaddr6, 16 ) == 0)
    {
        // "Point-to-Point net device %s: guest IPv6 address %s is the same as the host's; not used"
        WRMSG( HHC05112, "W", grp->ttifname, charip6 );
        return;
    }
#if defined( QETH_TUN_PROXY6 )
    if (tun_proxies6( grp, ipaddr6 ))
        tun_proxy( grp, AF_INET6, ipaddr6, 1 );
#endif
    if (tun_needs_route6( grp, ipaddr6 ))
        TUNTAP_SetRoute6( grp->ttifname, ipaddr6, 128, 1 );
}

/* A guest IPv6 address was unregistered                             */
static void tun_unregister6( OSA_GRP* grp, BYTE* ipaddr6 )
{
#if defined( QETH_TUN_PROXY6 )
    if (tun_proxies6( grp, ipaddr6 ))
        tun_proxy( grp, AF_INET6, ipaddr6, 0 );
#endif
    if (tun_needs_route6( grp, ipaddr6 ))
        TUNTAP_SetRoute6( grp->ttifname, ipaddr6, 128, 0 );
}

/* The guest's IPv6 addresses are all unregistered at once           */
static void tun_unregister_all6( OSA_GRP* grp )
{
    int i;

    for (i = 0; i < OSA_MAXIPV6; i++)
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE)
            tun_unregister6( grp, grp->ipaddr6[i].addr );
}

/* Do the IPv6 networks addr1/pfx1 and addr2/pfx2 clash? Two prefixes */
/* clash when they overlap: the host can route them into only one     */
/* interface. Two single addresses (/128) clash when they're equal.   */
/* A single address within another prefix doesn't (the host route of  */
/* the single address wins), e.g. a /128 ipaddr6 in the LAN's /64.    */
static int tun_clash6( const BYTE* addr1, int pfx1,
                       const BYTE* addr2, int pfx2 )
{
    int bits, i;

    if (pfx1 >= 128 || pfx2 >= 128)
        return pfx1 >= 128 && pfx2 >= 128 && memcmp( addr1, addr2, 16 ) == 0;

    bits = min( pfx1, pfx2 );
    for (i = 0; bits > 0; i++, bits -= 8)
    {
        BYTE mask = (bits >= 8) ? 0xFF : (BYTE)(0xFF << (8 - bits));
        if ((addr1[i] ^ addr2[i]) & mask)
            return 0;
    }
    return 1;
}

/* Warn when the ipaddr6 network of a group clashes with that of     */
/* another QETH group, or with an IPv6 network on one of the host's  */
/* interfaces: the host can route it into only one of them, so the   */
/* other one's guest gets no IPv6 traffic (and adding the route a    */
/* second time fails without a message). Called once the group is   */
/* complete.                                                          */
static void tun_check_prefix6( DEVBLK* dev, OSA_GRP* grp )
{
    DEVBLK*  odev;
    OSA_GRP* ogrp;
    char     what[ 64 ];
    char     owner[ 64 ];
    int      pfxlen = tun_pfxlen6( grp );
    struct ifaddrs *ifap, *ifa;

    if (!grp->ttipaddr6 || grp->l2tap)
        return;

    MSGBUF( what, "%s/%d", grp->ttipaddr6, pfxlen );

    /* The other QETH groups (their TUNs may not exist yet) */
    for (odev = sysblk.firstdev; odev; odev = odev->nextdev)
    {
        if (!odev->allocated || odev->hnd != dev->hnd || odev->member
            || !odev->group || odev->group == dev->group
            || !(ogrp = (OSA_GRP*)odev->group->grp_data)
            || !ogrp->ttipaddr6 || ogrp->l2tap)
            continue;
        if (tun_clash6( grp->confipaddr6, pfxlen,
                        ogrp->confipaddr6, tun_pfxlen6( ogrp ) ))
        {
            char other[ 64 ];
            MSGBUF( other, "%s/%d", ogrp->ttipaddr6, tun_pfxlen6( ogrp ) );
            MSGBUF( owner, "%1d:%04X", SSID_TO_LCSS( odev->ssid ), odev->devnum );
            // HHC05115 "%1d:%04X %s: ipaddr6 %s clashes with %s of %s; the host can route it into only one of them"
            WRMSG( HHC05115, "W", LCSS_DEVNUM, dev->typname, what, other, owner );
        }
    }

    /* The host's interfaces (but not the other groups' TUNs again) */
    if (getifaddrs( &ifap ) != 0)
        return;
    for (ifa = ifap; ifa; ifa = ifa->ifa_next)
    {
        struct sockaddr_in6* sin6;
        const BYTE* m;
        char  other[ 64 ];
        char  addr[ 46 ];
        int   opfx = 0, i, b, ours = 0;

        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET6
            || !ifa->ifa_netmask || !ifa->ifa_name)
            continue;
        sin6 = (struct sockaddr_in6*) ifa->ifa_addr;
        if (IN6_IS_ADDR_LINKLOCAL( &sin6->sin6_addr )
            || IN6_IS_ADDR_LOOPBACK( &sin6->sin6_addr )
            || IN6_IS_ADDR_MULTICAST( &sin6->sin6_addr ))
            continue;

        for (odev = sysblk.firstdev; odev && !ours; odev = odev->nextdev)
            if (odev->allocated && odev->hnd == dev->hnd && !odev->member
                && odev->group && odev->group->grp_data
                && strcmp( ((OSA_GRP*)odev->group->grp_data)->ttifname,
                           ifa->ifa_name ) == 0)
                ours = 1;
        if (ours)
            continue;

        m = (const BYTE*) &((struct sockaddr_in6*) ifa->ifa_netmask)->sin6_addr;
        for (i = 0; i < 16; i++)
            for (b = 7; b >= 0; b--)
                if (m[i] & (1 << b))
                    opfx++;

        if (tun_clash6( grp->confipaddr6, pfxlen,
                        (const BYTE*) &sin6->sin6_addr, opfx ))
        {
            hinet_ntop( AF_INET6, &sin6->sin6_addr, addr, sizeof( addr ));
            MSGBUF( other, "%s/%d", addr, opfx );
            // HHC05115 "%1d:%04X %s: ipaddr6 %s clashes with %s of %s; the host can route it into only one of them"
            WRMSG( HHC05115, "W", LCSS_DEVNUM, dev->typname, what, other, ifa->ifa_name );
        }
    }
    freeifaddrs( ifap );
}
#endif // defined( HERC_TUN_ROUTE6 )

#if defined( QETH_TUN_PROXY )
/* Hercules is shutting down: withdraw the guest's published          */
/* addresses while hercifc is still there (see tun_proxy).            */
static void tun_proxy_term( void* arg )
{
    OSA_GRP* grp = (OSA_GRP*) arg;
    int      i;

    if (!grp->ttproxy || grp->l2tap)
        return;
    if (grp->ttipaddr)
        for (i = 0; i < OSA_MAXIPV4; i++)
            if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE
                && tun_routable4( grp->ipaddr4[i].addr )
                && memcmp( grp->ipaddr4[i].addr, grp->confipaddr4, 4 ) != 0)
                TUNTAP_SetProxy( grp->ttproxy, AF_INET, grp->ipaddr4[i].addr, 0 );
#if defined( QETH_TUN_PROXY6 )
    for (i = 0; i < OSA_MAXIPV6; i++)
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE
            && tun_proxies6( grp, grp->ipaddr6[i].addr ))
            TUNTAP_SetProxy( grp->ttproxy, AF_INET6, grp->ipaddr6[i].addr, 0 );
#endif
}
#endif // defined( QETH_TUN_PROXY )

/*-------------------------------------------------------------------*/
/* Register local IPv6 address                                       */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*   -1  The table is full                                           */
/*    0  The IPv6 address was added to the table                     */
/*    1  The IPv6 address was already in the table                   */
static int register_ipv6(OSA_GRP* grp, DEVBLK* dev, BYTE *ipaddr6)
{
int i;
char charip6[48];
    /* Check whether the IPv6 address is already registered. */
    for (i = 0; i < OSA_MAXIPV6; i++)
    {
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE &&
            memcmp(grp->ipaddr6[i].addr, ipaddr6, 16) == 0)
        {
            return 1;
        }
    }
    /* Register the previously unknown IPv6 address. */
    for (i = 0; i < OSA_MAXIPV6; i++)
    {
        if (grp->ipaddr6[i].type == IPV6_TYPE_NONE)
        {
            memcpy(grp->ipaddr6[i].addr, ipaddr6, 16);
            grp->ipaddr6[i].type = IPV6_TYPE_INUSE;
            hinet_ntop( AF_INET6, ipaddr6, charip6, sizeof(charip6) );
            // HHC03805 "%1d:%04X %s: s: Registered guest IP address %s"
            WRMSG(HHC03805, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                    charip6 );
#if defined( HERC_TUN_ROUTE6 )
            tun_register6( grp, ipaddr6, charip6 );
#endif
            return 0;
        }
    }
    /* Oh dear, the IPv6 address table is full. */
    hinet_ntop( AF_INET6, ipaddr6, charip6, sizeof(charip6) );
    // HHC03806 "%1d:%04X %s: s: Cannot register guest IP address %s"
    WRMSG(HHC03806, "E", LCSS_DEVNUM, dev->typname, grp->ttifname,
          charip6 );
    return -1;
}

/*-------------------------------------------------------------------*/
/* Unregister local IPv6 address                                     */
/*-------------------------------------------------------------------*/
/* The returned values are:-                                         */
/*    0  The IPv6 address was removed from the table                 */
/*    1  The IPv6 address was not in the table                       */
static int unregister_ipv6(OSA_GRP* grp, DEVBLK* dev, BYTE *ipaddr6)
{
int i;
char charip6[48];
    /* Check whether the IPv6 address is registered. */
    for (i = 0; i < OSA_MAXIPV6; i++)
    {
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE &&
            memcmp(grp->ipaddr6[i].addr, ipaddr6, 16) == 0)
        {
            grp->ipaddr6[i].type = IPV6_TYPE_NONE;
            memset(grp->ipaddr6[i].addr, 0, 16);
#if defined( HERC_TUN_ROUTE6 )
            tun_unregister6( grp, ipaddr6 );
#endif
            hinet_ntop( AF_INET6, ipaddr6, charip6, sizeof(charip6) );
            // HHC03807 "%1d:%04X %s: %s: Unregistered guest IP address %s"
            WRMSG(HHC03807, "I", LCSS_DEVNUM, dev->typname, grp->ttifname,
                    charip6 );
            return 0;
        }
    }
    /* Oh dear, the IPv6 address wasn't registered. */
    hinet_ntop( AF_INET6, ipaddr6, charip6, sizeof(charip6) );
    // HHC03808 "%1d:%04X %s: %s: Cannot unregister guest IP address %s"
    WRMSG(HHC03808, "W", LCSS_DEVNUM, dev->typname, grp->ttifname,
            charip6 );
    return 1;
}

/*-------------------------------------------------------------------*/
/* Unregister all local IPv6 addresses                               */
/*-------------------------------------------------------------------*/
/* The returned value is:-                                           */
/*    0  All IPv6 addresses were removed from the table              */
static int unregister_all_ipv6(OSA_GRP* grp)
{
int i;
#if defined( HERC_TUN_ROUTE6 )
    tun_unregister_all6( grp );
#endif
    for (i = 0; i < OSA_MAXIPV6; i++)
    {
        grp->ipaddr6[i].type = IPV6_TYPE_NONE;
        memset(grp->ipaddr6[i].addr, 0, 16);
    }
    grp->ra_last = 0;           /* (a new guest gets an RA right away) */
    return 0;
}


/*-------------------------------------------------------------------*/
/* QETH pipe read/write/select...                                    */
/*-------------------------------------------------------------------*/
#define  QETH_TEMP_PIPE_ERROR( errnum )  ( errnum == HSO_EINTR    ||  \
                                           errnum == HSO_EAGAIN   ||  \
                                           errnum == HSO_EALREADY ||  \
                                           errnum == HSO_EWOULDBLOCK )

static int qeth_select (int nfds, fd_set* rdset, struct timeval* tv)
{
    int rc, errnum;
    PTT_QETH_TRACE( "b4 select", 0,0,0 );
    for (;;)
    {
        /* Do the select */
        rc = select( nfds, rdset, NULL, NULL, tv );
        /* Get error code */
        errnum = HSO_errno;
        /* Return if successful */
        if (rc >= 0)
            break;
        /* Return if non-temporary error */
        if (!QETH_TEMP_PIPE_ERROR( errnum ))
            break;
        /* Otherwise pause before retrying */
        sched_yield();
    }
    if (rc <= 0)
        errno = errnum;
    PTT_QETH_TRACE( "af select", 0,0,0 );
    return rc;
}
static int qeth_read_pipe (int fd, OSA_PIME* pime)
{
    char* msg = (char*)pime;
    int len = 0;
    int rem = 0;
    int errnum = 0;
    int rc;
    PTT_QETH_TRACE( "b4 rdpipe", 0,0,pime->signal );
    for (;;)
    {   /* Start of for(;;) to read first byte */
        rc = read_pipe( fd, msg, 1 );
        if (rc > 0)
        {
            len = pime->length;
            msg += 1;
            rem = len - 1;
            break;
        }
        errnum = HSO_errno;
        if (!QETH_TEMP_PIPE_ERROR( errnum ))
            break;
        sched_yield();
    }   /* End of for(;;) to read first byte */
    if (rc > 0)
    {
        for (;;)
        {   /* Start of for(;;) to read remaining byte(s) */
            rc = read_pipe( fd, msg, rem );
            if (rc > 0)
            {
                msg += rc;
                rem -= rc;
                if (rem) continue;
                rc = len;
                break;
            }
            errnum = HSO_errno;
            if (!QETH_TEMP_PIPE_ERROR( errnum ))
                break;
            sched_yield();
        }   /* End of for(;;) to read remaining byte(s) */
    }
    if (rc <= 0)
        errno = errnum;
    PTT_QETH_TRACE( "af rdpipe", 0,rc,pime->signal );
    return rc;
}
static int qeth_write_pipe (int fd, OSA_PIME* pime)
{
    char* msg = (char*)pime;
    int len = pime->length;
    int wrt = 0;
    int errnum = 0;
    int rc;

    PTT_QETH_TRACE( "b4 wrpipe", 0,len,pime->signal );
    for (;;)
    {
        rc = write_pipe( fd, msg, len );
        if (rc > 0)
        {
            wrt += rc;
            msg += rc;
            len -= rc;
            if (len) continue;
            rc = wrt;
            break;
        }
        errnum = HSO_errno;
        if (!QETH_TEMP_PIPE_ERROR( errnum ))
            break;
        sched_yield();
    }
    if (rc <= 0)
        errno = errnum;
    PTT_QETH_TRACE( "af wrpipe", 0,rc,pime->signal );
    return rc;
}


/*-------------------------------------------------------------------*/
/*  Helper macro to call "qeth_errnum_msg()" function                */
/*-------------------------------------------------------------------*/
#define QERRMSG( dev, grp, errnum, msgcode, errmsg )  \
    qeth_errnum_msg( (dev), (grp), (errnum), (msgcode), (errmsg), \
        __FUNCTION__, __FILE__, __LINE__ )

/*-------------------------------------------------------------------*/
/* Issue generic error message with return code and strerror msg.    */
/* Returns the same errnum value that was passed.                    */
/*-------------------------------------------------------------------*/
static int qeth_errnum_msg( DEVBLK* dev, OSA_GRP* grp,
                            int errnum, char* msgcode, char* errmsg,
                            const char* func, const char* filename, int line )
{
    char strerr[256] = {0};
    char msgbuf[256] = {0};
    char msgloc[256] = {0};

    if (errnum >= 0)
        STRLCPY( strerr, strerror( errnum ));
    else
        STRLCPY( strerr, "An unidentified error has occurred" );

    /* Manually identify ACTUAL source of error if emsgloc is enabled,
       since normal emsgloc identifies US as source which doesn't help.
    */
    if (MLVL( EMSGLOC ) && (0
        || 'S' == *msgcode
        || 'E' == *msgcode
        || 'W' == *msgcode
    ))
        MSGBUF( msgloc, "%s() at %s(%d): ",
            func, TRIMLOC( filename ), line );

    /* "function() failed, rc=99 (0x00000063): an error occurred" */
    MSGBUF( msgbuf, "%s%s, rc=%d (0x%08X): %s",
        msgloc, errmsg, errnum, errnum, strerr );

    // HHC03996 "%1d:%04X %s: %s: %s"
    if (str_caseless_eq( "E", msgcode ))
        WRMSG( HHC03996, "E", LCSS_DEVNUM,
            dev->typname, grp->ttifname, msgbuf );
    else if (str_caseless_eq( "W", msgcode ))
        WRMSG( HHC03996,      "W", LCSS_DEVNUM,
            dev->typname, grp->ttifname, msgbuf );
    else
        WRMSG( HHC03996, "I", LCSS_DEVNUM,
            dev->typname, grp->ttifname, msgbuf );

    return errnum;
}


/*-------------------------------------------------------------------*/
/* Report what values we are using                                   */
/*-------------------------------------------------------------------*/
static void qeth_report_using( DEVBLK *dev, OSA_GRP *grp )
{
    char not[8];
    STRLCPY( not, grp->enabled ? "" : "not " );

    // HHC03997 "%1d:%04X %s: Interface %s %susing %s %s"
    WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
        grp->ttifname, not, "MAC address", grp->tthwaddr );

    if (grp->l3 && grp->ttipaddr)
    {
        WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
             grp->ttifname, not, "IP address", grp->ttipaddr );

        if(grp->ttnetmask)
        {
            WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
                grp->ttifname, not, "subnet mask", grp->ttnetmask );
        }
    }

    if (grp->l3 && grp->ttipaddr6)
    {
        WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
            grp->ttifname, not, "IP address", grp->ttipaddr6 );

        if(grp->ttpfxlen6)
        {
            WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
                grp->ttifname, not, "prefix length", grp->ttpfxlen6 );
        }
    }

    if (grp->ttmtu)
    {
        WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
            grp->ttifname, not, "MTU", grp->ttmtu );
    }

#if defined( ENABLE_IPV6 )
    if (grp->l3 && grp->enabled)
    {
        // HHC03997 "%1d:%04X %s: Interface %s %susing %s %s"
        WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
            grp->ttifname, not, "drive MAC address", grp->szDriveMACAddr );
        // HHC03997 "%1d:%04X %s: Interface %s %susing %s %s"
        WRMSG( HHC03997, "I", LCSS_DEVNUM, dev->typname,
            grp->ttifname, not, "drive IP address", grp->szDriveLLAddr6 );
    }
#endif
}


/*-------------------------------------------------------------------*/
/* Enable the TUNTAP interface  (set IFF_UP flag)                    */
/*-------------------------------------------------------------------*/
static int qeth_enable_interface (DEVBLK *dev, OSA_GRP *grp)
{
    int rc;
    int flags;

    if (grp->enabled)
        return 0;

    flags = ( 0
            | IFF_UP
            | IFF_ALLMULTI
            | IFF_BROADCAST
#if defined( TUNTAP_IFF_RUNNING_NEEDED )
            | IFF_RUNNING
#endif
#if defined( OPTION_W32_CTCI )
            | (grp->debugmask ? IFF_DEBUG : 0)
#endif
            | (grp->promisc ? IFF_PROMISC : 0)
            /* In l2tap mode the device's own MAC intentionally differs from
               the emulated OSA MAC, so the TAP needs promiscuous mode to see
               the frames addressed to it. */
            | (grp->l2tap ? IFF_PROMISC : 0)
            );

#if !defined( HAVE_NET_IF_UTUN_H )

    rc = TUNTAP_SetFlags( grp->ttifname, flags );
    if (rc != 0)
    {
        QERRMSG( dev, grp, errno,
            "E", "qeth_enable_interface() failed" );
        return rc;
    }

#else

    UNREFERENCED( rc );
    UNREFERENCED( flags );
    
#endif // !defined( HAVE_NET_IF_UTUN_H )    

    grp->enabled = 1;
    qeth_report_using( dev, grp );

    return 0;
}


/*-------------------------------------------------------------------*/
/* Disable the TUNTAP interface  (clear IFF_UP flag)                 */
/*-------------------------------------------------------------------*/
/* Clearing the IFF_UP flag is only done on Windows, as, on *nix,    */
/* clearing and then setting the IFF_UP flag causes interface        */
/* IP addresses to be lost.                                          */
/*-------------------------------------------------------------------*/
static int qeth_disable_interface (DEVBLK *dev, OSA_GRP *grp)
{
    if (!grp->enabled)
        return 0;

#if defined( OPTION_W32_CTCI )
    {
        int rc;
        int flags;

        flags = ( 0
                | IFF_ALLMULTI
                | IFF_BROADCAST
#if defined( TUNTAP_IFF_RUNNING_NEEDED )
                | IFF_RUNNING
#endif
                | (grp->debugmask ? IFF_DEBUG : 0)
                | (grp->promisc ? IFF_PROMISC : 0)
                );

        rc = TUNTAP_SetFlags( grp->ttifname, flags );
        if (rc != 0)
        {
            QERRMSG( dev, grp, errno,
                "E", "qeth_disable_interface() failed" );
            return rc;
        }
    }
#endif /* defined( OPTION_W32_CTCI ) */

    grp->enabled = 0;
    qeth_report_using( dev, grp );

    return 0;
}


/*-------------------------------------------------------------------*/
/* Create the TUNTAP interface                                       */
/*-------------------------------------------------------------------*/
static int qeth_create_interface (DEVBLK *dev, OSA_GRP *grp)
{
    int i, rc;
    char buf[64];

    /* We should only ever be called ONCE */
    if (grp->ttfd >= 0)
    {
        DBGTRC( dev, "ERROR: TUNTAP Interface already exists!" );
        ASSERT(0);              /* (Oops!) */
        return -1;              /* Return failure */
    }

    /* Create the new interface by opening the TUNTAP device */
    if ((rc = TUNTAP_CreateInterface
    (
        grp->ttdev,
        0
            | IFF_NO_PI
            | IFF_OSOCK
            | (( grp->l3 && !grp->l2tap ) ? IFF_TUN : IFF_TAP )
        ,
        &grp->ttfd,
        grp->ttifname,
        &grp->internal

    )) != 0)
        return QERRMSG( dev, grp, errno,
            "E", "TUNTAP_CreateInterface() failed" );

    /* Update DEVBLK file descriptors */
    for (i=0; i < dev->group->acount; i++)
        dev->group->memdev[i]->fd = grp->ttfd;

    // HHC00901 "%1d:%04X %s: interface %s, type %s opened"
    WRMSG( HHC00901, "I", SSID_TO_LCSS(dev->ssid),
                         dev->devnum,
                         dev->typname,
                         grp->ttifname,
                         (( grp->l3 && !grp->l2tap ) ? "TUN" : "TAP"));

    /* Set NON-Blocking mode by disabling Blocking mode */
    if ((rc = socket_set_blocking_mode(grp->ttfd,0)) != 0)
        QERRMSG( dev, grp, rc,
            "W", "socket_set_blocking_mode() failed" );

    /* Set the interface's MTU size, if possible */
    {
        /* Save original requested value, if any */
        char*  ttmtu  = grp->ttmtu ? strdup( grp->ttmtu ) : NULL;
        U16    uMTU   = ttmtu ? (U16) atoi( ttmtu ) : 0;

        /* Retrieve the interface's actual MTU */
        free( grp->ttmtu );
        grp->ttmtu = NULL;
        grp->uMTU  = 0;
        InitMTU( dev, grp );  /* get interface's mtu value */
        ASSERT( grp->ttmtu );
        ASSERT( grp->uMTU  );

        /* Decrease their requested MTU if necessary */
        if (ttmtu)
        {
            if (uMTU > grp->uMTU)
            {
                // "%1d:%04X %s: %s: Requested MTU %s too large; decreasing to %s bytes"
                WRMSG( HHC03809, "W", LCSS_DEVNUM,
                    dev->typname, grp->ttifname, ttmtu, grp->ttmtu );
                free( ttmtu );
                ttmtu = NULL;
            }
            else /* Use their requested value */
            {
                free( grp->ttmtu );
                grp->ttmtu = ttmtu;
                grp->uMTU  = uMTU;
            }

            MSGBUF( buf, "TUNTAP_SetMTU(%s) failed", grp->ttmtu );
            if ((rc = TUNTAP_SetMTU( grp->ttifname, grp->ttmtu )) != 0)
                return QERRMSG( dev, grp, errno, "E", buf );
        }
    }

#if defined( OPTION_TUNTAP_SETMACADDR )
    /* Make sure the interface has a valid MAC address.      */
    /* TUN's of course don't have MAC addresses, only TAP's. */
    if (grp->tthwaddr) {
        /* NOTE: in the opt-in l2tap mode the OSA MAC is only used inside
           the emulated frames; it must NOT be assigned to the TAP device.
           A bridge keeps a "local" FDB entry for each port's own MAC and
           would consume the frames addressed to the OSA MAC instead of
           forwarding them to the TAP, so nothing would ever be received. */
        if (!grp->l3)
        {
            if ((rc = TUNTAP_SetMACAddr( grp->ttifname, grp->tthwaddr )) != 0)
            {
                MSGBUF( buf, "TUNTAP_SetMACAddr(%s) failed", grp->tthwaddr );
                return QERRMSG( dev, grp, errno, "E", buf );
            }
        }
    }
#endif

    /* Make sure the interface has a valid MAC address.      */
    /* TUN's of course don't have MAC addresses, only TAP's, */
    /* but we need to keep up a pretence.                    */
    InitMACAddr( dev, grp );

    /* If possible, assign an IPv4 address to the guest interface */
    if (1
#if defined( OPTION_W32_CTCI )
        && grp->l3
#endif
        && !grp->l2tap
        && grp->ttipaddr
    )
    {
#if defined( OPTION_W32_CTCI )
        if ((rc = TUNTAP_SetDestAddr( grp->ttifname,grp->ttipaddr )) != 0)
        {
            char buf[64];
            MSGBUF( buf, "TUNTAP_SetDestAddr(\"%s\") failed", grp->ttipaddr );
            return QERRMSG( dev, grp, errno, "E", buf );
        }
#elif defined( HAVE_NET_IF_UTUN_H )
        
#else /* Linux - and FreeBSD, albeit not very pretty */
        if ((rc = TUNTAP_SetIPAddr( grp->ttifname, grp->ttipaddr )) != 0)
        {
            char buf[64];
            MSGBUF( buf, "TUNTAP_SetIPAddr(\"%s\") failed", grp->ttipaddr );
            return QERRMSG( dev, grp, errno, "E", buf );
        }
#endif /* CTCI-WIN or Linux */
    }

    /* Same thing with the IPv4 subnet mask */
#if defined( OPTION_TUNTAP_SETNETMASK )
    if(
#if defined( OPTION_W32_CTCI )
       grp->l3 &&
#endif
       !grp->l2tap &&
                  grp->ttnetmask)
    {
        if ((rc = TUNTAP_SetNetMask( grp->ttifname, grp->ttnetmask )) != 0)
        {
            MSGBUF( buf, "TUNTAP_SetNetMask(%s) failed", grp->ttnetmask );
            return QERRMSG( dev, grp, errno, "E", buf );
        }
    }
#endif /* defined( OPTION_TUNTAP_SETNETMASK ) */

    /* Assign it an IPv6 address too, if possible */
#if defined( ENABLE_IPV6 )
    if(
#if defined( OPTION_W32_CTCI )
       grp->l3 &&
#endif
       !grp->l2tap &&
                  grp->ttipaddr6)
    {
#if defined( HAVE_NET_IF_UTUN_H )
        /* macOS utun: the host IPv6 address gets no destination, and    */
        /* the ipaddr6 prefix is routed into the utun right away; guest  */
        /* addresses outside it get host routes when the guest registers */
        /* them (see tun_register6).                                     */
        if ((rc = TUNTAP_SetUtunIPAddr6( grp->ttifname, grp->ttipaddr6,
                                         grp->ttpfxlen6 )) != 0)
        {
            MSGBUF( buf, "TUNTAP_SetUtunIPAddr6(%s) failed", grp->ttipaddr6 );
            return QERRMSG( dev, grp, errno, "E", buf );
        }
        if (tun_pfxlen6( grp ) < 128)
            TUNTAP_SetRoute6( grp->ttifname, grp->confipaddr6,
                              tun_pfxlen6( grp ), 1 );
#else
        if((rc = TUNTAP_SetIPAddr6(grp->ttifname, grp->ttipaddr6, grp->ttpfxlen6)) != 0)
        {
            MSGBUF( buf, "TUNTAP_SetIPAddr6(%s) failed", grp->ttipaddr6 );
            return QERRMSG( dev, grp, errno, "E", buf );
        }
#endif // defined( HAVE_NET_IF_UTUN_H )
    }
#endif /* defined( ENABLE_IPV6 ) */

    return 0;
}


/*-------------------------------------------------------------------*/
/* Multiple data paths                                               */
/*-------------------------------------------------------------------*/
/* A group of more than three devices can have more than one data    */
/* device: the guest opens one ULP connection (data path) per data   */
/* device, e.g. z/OS one for its IPAQENET and one for its IPAQENET6  */
/* interface. Each data device runs its own ACTIVATE QUEUES loop and */
/* writes its output to the one TUN; one of them reads the TUN and,  */
/* in Layer 3 mode over TUN, hands each packet to the data device    */
/* whose data path carries its protocol (see dp_dispatch).           */
/*-------------------------------------------------------------------*/
#define QETH_MULTI_DP( dev )  ((dev)->group->members > OSA_GROUP_SIZE)

/* Are TUN packets dispatched to the data devices by protocol?       */
#define DP_DISPATCH( dev, grp )  (QETH_MULTI_DP( dev ) && (grp)->l3 && !(grp)->l2tap)

/* Most packets waiting for one data device before more are dropped  */
#define DP_MAX_WAITING  1024

/* Log a data path event (debugupdown, groups of more than 3 only)   */
static void dp_trace( DEVBLK* dev, const char* fmt, ... )
{
    char     buf[256];
    va_list  vargs;
    OSA_GRP* grp = (OSA_GRP*)dev->group->grp_data;

    if (!QETH_MULTI_DP( dev ) || !grp || !(grp->debugmask & DBGQETHUPDOWN))
        return;

    va_start( vargs, fmt );
    vsnprintf( buf, sizeof( buf ), fmt, vargs );
    va_end( vargs );

    // HHC03991 "%1d:%04X %s: %s"
    WRMSG( HHC03991, "I", LCSS_DEVNUM, dev->typname, buf );
}

static U32 dp_token( const BYTE* token )
{
    U32 u;
    FETCH_FW( u, token );
    return u;
}

/* Find the data path whose host ULP connection token is 'token'. */
static OSA_DPATH* dp_find( OSA_GRP* grp, const BYTE* token )
{
    int i;
    for (i = 0; i < grp->ndpath; i++)
        if (memcmp( grp->dpath[i].htulpconn, token, MPC_TOKEN_LENGTH ) == 0)
            return &grp->dpath[i];
    return NULL;
}

/* Has any data path started its LAN (STARTLAN without STOPLAN)?     */
static int dp_any_started( OSA_GRP* grp )
{
    int i;
    for (i = 0; i < grp->ndpath; i++)
        if (grp->dpath[i].started)
            return 1;
    return 0;
}

/* A data path stopped (STOPLAN), or is being set up again: forget  */
/* the guest addresses of its protocol, unless another started path  */
/* carries that protocol too. With one data device this happens when */
/* the read device halts, or at ULP_ENABLE, but with more the read   */
/* device stays up for the other paths, and when the path starts     */
/* again the guest registers its addresses again (SETIP), which a    */
/* still registered address would fail (IPA_RC_IP_ADDR_ALREADY_USED).*/
static void dp_forget_addrs( DEVBLK* dev, OSA_GRP* grp, OSA_DPATH* dp )
{
    BYTE others = 0;
    int  i;

    if (!dp || !dp->proto || !QETH_MULTI_DP( dev ))
        return;
    for (i = 0; i < grp->ndpath; i++)
        if (&grp->dpath[i] != dp && grp->dpath[i].started)
            others |= grp->dpath[i].proto;

    if ((dp->proto & DPATH_IPV4) && !(others & DPATH_IPV4))
    {
        dp_trace( dev, "DP data device %04X: IPv4 addresses unregistered", dp->ddev );
        unregister_all_ipv4( grp );
    }
    if ((dp->proto & DPATH_IPV6) && !(others & DPATH_IPV6))
    {
        dp_trace( dev, "DP data device %04X: IPv6 addresses unregistered", dp->ddev );
        unregister_all_ipv6( grp );
    }
}

/* The data device for a packet of IP version 'ver' (4 or 6): the    */
/* active data device whose data path carries that protocol. NULL if */
/* a data path carries it but its device isn't active, i.e. drop the */
/* packet; 'dflt' if no data path claims the protocol (yet).         */
static DEVBLK* dp_target( DEVBLK* dflt, OSA_GRP* grp, int ver )
{
    BYTE    bit = (ver == 6) ? DPATH_IPV6 : DPATH_IPV4;
    int     claimed = 0;
    int     i, m;
    DEVGRP* group = dflt->group;

    for (i = 0; i < grp->ndpath; i++)
    {
        if (!(grp->dpath[i].proto & bit))
            continue;
        claimed = 1;
        for (m = 0; m < group->members; m++)
        {
            DEVBLK* d = group->memdev[m];
            if (d && d->devnum == grp->dpath[i].ddev
                  && d->qdio.acqstate == ACQ_STATE_ACTIVE)
                return d;
        }
    }
    return claimed ? NULL : dflt;
}

/* Queue an IP packet for a data device's input queues and wake up   */
/* its ACTIVATE QUEUES loop. 'dev' is the device that has it; with   */
/* several data devices the packet goes to the one for its protocol. */
/* The buffer is freed if no data device can take it.                */
static void dp_queue_packet( DEVBLK* dev, OSA_GRP* grp, OSA_BHR* bhr )
{
    DEVBLK*  to = dev;
    OSA_PIME pime;
    int      wake;

    if (DP_DISPATCH( dev, grp ))
    {
        BYTE* pkt = (BYTE*)bhr + SizeBHR;
        to = dp_target( dev, grp, pkt[0] >> 4 );
        if (!to || DDS( to )->l3r.numbhr >= DP_MAX_WAITING)
        {
            dev->qdio.dropcnt++;
            if (grp->debugmask & DBGQETHDROP)
            {
                // "%1d:%04X %s: %s: Input dropped: %s"
                WRMSG( HHC03810, "W", LCSS_DEVNUM, dev->typname, grp->ttifname,
                    to ? "Data device not taking input" : "No active data device for the protocol" );
            }
            if (bhr->content) free( bhr->content );
            free( bhr );
            return;
        }
    }

    /* Wake up the ACTIVATE QUEUES loop to pass it on to the guest. */
    /* When dispatching, only another device's loop is woken, and   */
    /* only when its chain was empty: the loop empties its chain    */
    /* each time round, and a wakeup per packet could fill the pipe.*/
    wake = !DP_DISPATCH( dev, grp )
        || (to != dev && DDS( to )->l3r.numbhr == 0);

    add_buffer_to_chain( &DDS( to )->l3r, bhr );

    if (!wake)
        return;

    memset( &pime, 0, sizeof(OSA_PIME) );
    pime.length = 2;
    pime.signal = QDSIG_WAKEUP;
    VERIFY( qeth_write_pipe( DDS( to )->ppfd[1], &pime ) == 2 );
}


/*-------------------------------------------------------------------*/
/* Adapter Command Routine                                           */
/*-------------------------------------------------------------------*/
static void osa_adapter_cmd(DEVBLK *dev, MPC_TH *req_th, int datalen)
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

OSA_BHR *rsp_bhr;

MPC_RRH *req_rrh;
/* MPC_PH  *req_ph; */

U32 offrrh;
U16 offph;

    /* Point to request MPC_RRH and MPC_PH. */
    FETCH_FW(offrrh,req_th->offrrh);
    req_rrh = (MPC_RRH*)((BYTE*)req_th+offrrh);
    FETCH_HW(offph,req_rrh->offph);
    /* req_ph = (MPC_PH*)((BYTE*)req_rrh+offph); */

    switch(req_rrh->type) {

    case RRH_TYPE_CM:
        strcat( dev->dev_data, "RRH_TYPE_CM" );  /* Prepare the contentstring */
        {
            MPC_PUK *req_puk;

            req_puk = mpc_point_puk( dev, req_th, req_rrh );

            switch(req_puk->type) {

            case PUK_TYPE_ENABLE:
                strcat( dev->dev_data, ": PUK_TYPE_ENABLE (CM_ENABLE)" );  /* Prepare the contentstring */
                rsp_bhr = process_cm_enable( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_SETUP:
                strcat( dev->dev_data, ": PUK_TYPE_SETUP (CM_SETUP)" );  /* Prepare the contentstring */
                rsp_bhr = process_cm_setup( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_TAKEDOWN:
                strcat( dev->dev_data, ": PUK_TYPE_TAKEDOWN (CM_TAKEDOWN)" );  /* Prepare the contentstring */
                rsp_bhr = process_cm_takedown( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_DISABLE:
                strcat( dev->dev_data, ": PUK_TYPE_DISABLE (CM_DISABLE)" );  /* Prepare the contentstring */
                rsp_bhr = process_cm_disable( dev, req_th, req_rrh, req_puk );
                break;

            default:
                // HHC03991 "%1d:%04X %s: %s"
                WRMSG( HHC03991, "W", LCSS_DEVNUM, dev->typname,
                    "Unknown PUK_TYPE_xxx (CM Unknown)" );
                net_data_trace( dev, (BYTE*)req_th, datalen, FROM_GUEST, 'I', "???", 0 );
                rsp_bhr = NULL;

            }

            dp_trace( dev, "DP %s, RRH token %08X",
                dev->dev_data, dp_token( req_rrh->token ));

            // Add response buffer to chain.
            add_buffer_to_chain( &grp->idx, rsp_bhr );
            signal_idx_event( grp );

        }
        break;

    /*  The RRH_TYPE_ULP requests enable/disable a specific data device. The  */
    /*  data device being enabled is identified by the ULP_SETUP PUS_0B       */
    /*  contents. The data device being disabled is identified by the token.  */
    /*  Note: The ULP_ENABLE, ULP_SETUP & ULP_ACTIVE exchanges also prepares  */
    /*  the token that identifies the data device in subsequent RRH_TYPE_IPA  */
    /*  requests & responses. QETH currently uses the constant 'QET5' for     */
    /*  the token, I wonder if it should be unique?                           */
    case RRH_TYPE_ULP:
        strcat( dev->dev_data, "RRH_TYPE_ULP" );  /* Prepare the contentstring */
        {
            MPC_PUK *req_puk;

            req_puk = mpc_point_puk(dev,req_th,req_rrh);

            switch(req_puk->type) {

            case PUK_TYPE_ENABLE:
                strcat( dev->dev_data, ": PUK_TYPE_ENABLE (ULP_ENABLE)" );  /* Prepare the contentstring */
                if (process_ulp_enable_extract( dev, req_th, req_rrh, req_puk ) != 0)
                {
                    rsp_bhr = NULL;
                    break;
                }
                if (grp->ttfd < 0)
                    if (qeth_create_interface( dev, grp ) != 0)
                        QERRMSG( dev, grp, -1,
                            "E", "qeth_create_interface() failed" );
                rsp_bhr = process_ulp_enable( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_SETUP:
                strcat( dev->dev_data, ": PUK_TYPE_SETUP (ULP_SETUP)" );  /* Prepare the contentstring */
                rsp_bhr = process_ulp_setup( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_ACTIVE:
                strcat( dev->dev_data, ": PUK_TYPE_ACTIVE (ULP_ACTIVE)" );  /* Prepare the contentstring */
                rsp_bhr = process_dm_act( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_TAKEDOWN:
                strcat( dev->dev_data, ": PUK_TYPE_TAKEDOWN (ULP_TAKEDOWN)" );  /* Prepare the contentstring */
                rsp_bhr = process_ulp_takedown( dev, req_th, req_rrh, req_puk );
                break;

            case PUK_TYPE_DISABLE:
                strcat( dev->dev_data, ": PUK_TYPE_DISABLE (ULP_DISABLE)" );  /* Prepare the contentstring */
                rsp_bhr = process_ulp_disable( dev, req_th, req_rrh, req_puk );
                break;

            default:
                // HHC03991 "%1d:%04X %s: %s"
                WRMSG( HHC03991, "W", LCSS_DEVNUM, dev->typname,
                    "Unknown PUK_TYPE_xxx (ULP Unknown)" );
                net_data_trace( dev, (BYTE*)req_th, datalen, FROM_GUEST, 'I', "???", 0 );
                rsp_bhr = NULL;
            }

            dp_trace( dev, "DP %s, RRH token %08X",
                dev->dev_data, dp_token( req_rrh->token ));

            // Add response buffer to chain.
            add_buffer_to_chain( &grp->idx, rsp_bhr );
            signal_idx_event( grp );
        }
        break;

    /*  The RRH_TYPE_IPA requests configure a specific data device            */
    /*  identified by the MPC_RRH->token variable. As QETH only supports a    */
    /*  group with a single data device, this isn't a problem (yet!).         */
    case RRH_TYPE_IPA:
        strcat( dev->dev_data, "RRH_TYPE_IPA" );  /* Prepare the contentstring */
        {
            MPC_TH  *rsp_th;
            MPC_RRH *rsp_rrh;
            MPC_PH  *rsp_ph;
            MPC_IPA *ipa;

            U32      rqsize;
            U32      offdata;
            U32      lendata;
//          U32      ackseq;

            U16      proto;
            char     protoc[10];
            OSA_DPATH* dp;          /* The data path it configures   */

            int      ipasize = SIZE_IPA;
            int      ipadatasize = -1;

            /* Allocate a buffer to which the request will be copied */
            /* and then modified, to become the response.            */
            FETCH_FW(rqsize,req_th->length);
            rsp_bhr = alloc_buffer( dev, rqsize + 4095 );
            if (!rsp_bhr)
                break;
            rsp_bhr->datalen = rqsize;

            /* Point to response MPC_TH. */
            rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);

            /* Copy request to response buffer. */
            memcpy(rsp_th,req_th,rqsize);

            /* Point to response MPC_RRH and MPC_PH. */
            rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th+offrrh);
            rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh+offph);

            /* Get the length of and point to response MPC_IPA and associated command. */
            FETCH_F3( lendata, rsp_ph->lendata );
            FETCH_FW( offdata, rsp_ph->offdata );
            ipa = (MPC_IPA*)((BYTE*)rsp_th + offdata);

            /* Modify the response MPC_TH and MPC_RRH. */
            /* STORE_FW( rsp_th->seqnum, 0 ); */
            /* (The ULP responses' sequence numbers carry on: with  */
            /* several data paths, a ULP exchange for one can come  */
            /* after the IPA commands for another have begun. They  */
            /* start afresh with each CM connection, at CM_ENABLE.) */
            grp->seqnumth = -2;
            STORE_FW( rsp_th->seqnum, ++grp->seqnumth );
            STORE_HW( rsp_th->unknown10, 0x0FFC );        /* !!! */
            rsp_rrh->proto = PROTOCOL_UNKNOWN;

            /* The request carries our ULP connection token for the data */
            /* path it configures; the response carries the guest's.     */
            dp = dp_find( grp, req_rrh->token );
            memcpy( rsp_rrh->token, dp ? dp->gtulpconn : grp->gtulpconn,
                    MPC_TOKEN_LENGTH );

            /* The data path's protocol: where the TUN's packets of */
            /* that protocol go when there are several data paths.  */
            FETCH_HW(proto,ipa->proto);
            if (dp)
            {
                BYTE bit = (proto == IPA_PROTO_IPV4) ? DPATH_IPV4
                         : (proto == IPA_PROTO_IPV6) ? DPATH_IPV6 : 0;
                if (bit && !(dp->proto & bit))
                {
                    dp->proto |= bit;
                    dp_trace( dev, "DP data device %04X carries IPv%c",
                        dp->ddev, bit == DPATH_IPV4 ? '4' : '6' );
                }
            }
            dp_trace( dev, "DP IPA cmd %02X proto %04X, RRH token %08X: data device %04X",
                ipa->cmd, proto, dp_token( req_rrh->token ),
                dp ? dp->ddev : 0xFFFF );

            /* Make a note of the protocol the request relates to. */
            FETCH_HW(proto,ipa->proto);
            if (proto == IPA_PROTO_IPV4) {
                strcpy( protoc, " (IPv4)" );
            } else if (proto == IPA_PROTO_IPV6) {
                strcpy( protoc, " (IPv6)" );
            } else {
                strcpy( protoc, "" );
            }

            switch(ipa->cmd) {

            case IPA_CMD_STARTLAN:  /* 0x01 : Start LAN operations */
                /* Note: the request MPC_IPA may be 16 or 20-bytes in length  */
                /* with nothing following, or may be 20-byte in length with   */
                /* an unpredictable number of bytes following. The response   */
                /* MPC_IPA we return is always 16-bytes in length with        */
                /* nothing following. There was a reason for this, I just     */
                /* wish, I could remember what it was! Something to do with   */
                /* z/VM TCPIP I think, but...                                 */
                {

                    strcat( dev->dev_data, ": IPA_CMD_STARTLAN" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);
                    grp->ipae0 |= IPA_SETADAPTERPARMS;
                    grp->ipae4 |= IPA_SETADAPTERPARMS;
                    grp->ipae6 |= IPA_SETADAPTERPARMS;

                    ipasize = SIZE_IPA_SHORT;
                    ipadatasize = 0;

                    if (dp)
                        dp->started = 1;

                    /* Enable the TUN or TAP interface */
                    VERIFY( qeth_enable_interface( dev, grp ) == 0);
                }
                /* end case IPA_CMD_STARTLAN:  0x01 */
                break;

            case IPA_CMD_STOPLAN:  /* 0x02 : Stop LAN operations */
                {
                    strcat( dev->dev_data, ": IPA_CMD_STOPLAN" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);
                    grp->ipae0 &= ~IPA_SETADAPTERPARMS;
                    grp->ipae4 &= ~IPA_SETADAPTERPARMS;
                    grp->ipae6 &= ~IPA_SETADAPTERPARMS;

                    /* Disable the TUN or TAP interface, unless another */
                    /* data path still uses it.                         */
                    if (dp)
                    {
                        dp->started = 0;
                        dp_forget_addrs( dev, grp, dp );
                    }
                    if (!dp_any_started( grp ))
                        VERIFY( qeth_disable_interface( dev, grp ) == 0);
                    else
                        dp_trace( dev, "DP STOPLAN: data device %04X stopped, TUN stays up",
                            dp ? dp->ddev : 0xFFFF );
                }
                /* end case IPA_CMD_STOPLAN:  0x02 */
                break;

            case IPA_CMD_SETVMAC:  /* 0x21 : Set Layer-2 MAC address */
                {
                MPC_IPA_MAC *ipa_mac = (MPC_IPA_MAC*)(ipa+1);
                int rc = 0;
#if defined( OPTION_W32_CTCI )
                char tthwaddr[32] = {0}; // 11:22:33:44:55:66
                BYTE was_enabled;
#endif

                    strcat( dev->dev_data, ": IPA_CMD_SETVMAC" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    /* Register the MAC address */
                    rc = register_mac(grp, dev, ipa_mac->macaddr, MAC_TYPE_UNICST);
                    if (rc == -1) {          /* MAC table full */
                        STORE_HW(ipa->rc, IPA_RC_L2_ADDR_TABLE_FULL);
                    } else if (rc == 1) {    /* MAC address in table */
                        STORE_HW(ipa->rc, IPA_RC_L2_DUP_MAC);
                    } else {                 /* MAC address added to table */
                        STORE_HW(ipa->rc, IPA_RC_SUCCESS);
                    }

#if defined( OPTION_W32_CTCI )
#if defined( OPTION_TUNTAP_SETMACADDR )
                    // PROGRAMMING NOTE: normally one should not change
                    // tuntap's MAC but due to the way Windows CTCI-WIN
                    // is implemented (designed) we MUST change the MAC
                    // for Windows. This is ONLY for Windows. For Linux
                    // we should leave the tuntap MAC alone (as-is).

                    /* We only set the interface MAC address if the MAC    */
                    /* address supplied by the guest is different to the   */
                    /* interface MAC address that is currently being used. */
                    if (memcmp( grp->iMAC, ipa_mac->macaddr, IFHWADDRLEN ) != 0)
                    {

                        /* Save guest MAC address */
                        MSGBUF( tthwaddr, "%02x:%02x:%02x:%02x:%02x:%02x"
                            ,ipa_mac->macaddr[0]
                            ,ipa_mac->macaddr[1]
                            ,ipa_mac->macaddr[2]
                            ,ipa_mac->macaddr[3]
                            ,ipa_mac->macaddr[4]
                            ,ipa_mac->macaddr[5]
                        );

                        was_enabled = grp->enabled ? TRUE : FALSE;

                        if (was_enabled)
                            VERIFY( qeth_disable_interface( dev, grp ) == 0);

                        rc = TUNTAP_SetMACAddr( grp->ttifname, tthwaddr );

                        if (rc == 0)
                        {
                            free( grp->tthwaddr );
                            grp->tthwaddr = strdup( tthwaddr );
                            memcpy( grp->iMAC, ipa_mac->macaddr, IFHWADDRLEN );
                        }

                        if (was_enabled)
                        {
                            rc = qeth_enable_interface( dev, grp );
                            VERIFY( rc == 0 );
                        }

                        if (rc != 0)
                        {
                            char msgbuf[256];
                            MSGBUF( msgbuf,
                                "IPA_CMD_SETVMAC(%s,%s) failed",
                                grp->ttifname, tthwaddr );
                            QERRMSG( dev, grp, errno, "E", msgbuf );
                            STORE_HW( ipa->rc, IPA_RC_FFFF );
                        }

                    }
#endif /* defined( OPTION_TUNTAP_SETMACADDR ) */
#endif /* defined( OPTION_W32_CTCI ) */

                }
                /* end case IPA_CMD_SETVMAC:  0x21 */
                break;

            case IPA_CMD_DELVMAC:  /* 0x22 : Delete Layer-2 MAC address */
                {
                MPC_IPA_MAC *ipa_mac = (MPC_IPA_MAC*)(ipa+1);
                int  rc;

                    strcat( dev->dev_data, ": IPA_CMD_DELVMAC" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    rc = unregister_mac(grp, dev, ipa_mac->macaddr, MAC_TYPE_UNICST, TRUE);
                    if (rc == 1) {           /* MAC address not in table */
                        STORE_HW(ipa->rc, IPA_RC_L2_MAC_NOT_FOUND);
                    } else {                 /* MAC address removed from table */
                        STORE_HW(ipa->rc, IPA_RC_SUCCESS);
                    }
                }
                /* end case IPA_CMD_DELVMAC:  0x22 */
                break;

            case IPA_CMD_SETGMAC:  /* 0x23 : Set Layer-2 Group Multicast address */
                {
                MPC_IPA_MAC *ipa_mac = (MPC_IPA_MAC*)(ipa+1);
                int  rc;

                    strcat( dev->dev_data, ": IPA_CMD_SETGMAC" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    rc = register_mac(grp, dev, ipa_mac->macaddr, MAC_TYPE_MLTCST);
                    if (rc == -1) {          /* MAC table full */
                        STORE_HW(ipa->rc, IPA_RC_L2_ADDR_TABLE_FULL);
                    } else if (rc == 1) {    /* MAC address in table */
                        STORE_HW(ipa->rc, IPA_RC_L2_DUP_MAC);
                    } else {                 /* MAC address added to table */
                        STORE_HW(ipa->rc, IPA_RC_SUCCESS);
                    }
                }
                /* end case IPA_CMD_SETGMAC:  0x23 */
                break;

            case IPA_CMD_DELGMAC:  /* 0x24 : Delete Layer-2 Group Multicast address */
                {
                MPC_IPA_MAC *ipa_mac = (MPC_IPA_MAC*)(ipa+1);
                int  rc;

                    strcat( dev->dev_data, ": IPA_CMD_DELGMAC" );  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    rc = unregister_mac(grp, dev, ipa_mac->macaddr, MAC_TYPE_MLTCST, TRUE);
                    if (rc == 1) {           /* MAC address not in table */
                        STORE_HW(ipa->rc, IPA_RC_L2_GMAC_NOT_FOUND);
                    } else {                 /* MAC address removed from table */
                        STORE_HW(ipa->rc, IPA_RC_SUCCESS);
                    }
                }
                /* end case IPA_CMD_DELGMAC:  0x24 */
                break;

            case IPA_CMD_SETVLAN:  /* 0x25 : Set Layer-2 VLAN */
                {
                    strcat( dev->dev_data, ": IPA_CMD_SETVLAN" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );               /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);

                    ipadatasize = 2;
                }
                /* end case IPA_CMD_SETVLAN:  0x25 */
                break;

            case IPA_CMD_DELVLAN:  /* 0x26 : Delete Layer-2 VLAN */
                {
                    strcat( dev->dev_data, ": IPA_CMD_DELVLAN" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );               /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);

                    ipadatasize = 2;
                }
                /* end case IPA_CMD_DELVLAN:  0x26 */
                break;

            case IPA_CMD_SETIP:  /* 0xB1 : Set Layer-3 IP unicast address */
                {
                MPC_IPA_SIP *ipa_sip = (MPC_IPA_SIP*)(ipa+1);
                U16  retcode;
                int  rc;
                U32  flags;
                char ipaddr[16] = {0};
                char ipmask[16] = {0};
#if defined( OPTION_W32_CTCI )
                BYTE was_enabled;
#endif

                    strcat( dev->dev_data, ": IPA_CMD_SETIP" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );             /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    retcode = IPA_RC_OK;

                    if (proto == IPA_PROTO_IPV4)
                    {
                      /* Save guest IPv4 address and netmask.        */
                      /* Note: ipa_sip->data.ip4.mask often contains */
                      /* 0xFFFFFF00, irrespective of the subnet mask */
                      /* the guest is actually using.                */
                      MSGBUF(ipaddr,"%d.%d.%d.%d",ipa_sip->data.ip4.addr[0],
                                                  ipa_sip->data.ip4.addr[1],
                                                  ipa_sip->data.ip4.addr[2],
                                                  ipa_sip->data.ip4.addr[3]);
                      MSGBUF(ipmask,"%d.%d.%d.%d",ipa_sip->data.ip4.mask[0],
                                                  ipa_sip->data.ip4.mask[1],
                                                  ipa_sip->data.ip4.mask[2],
                                                  ipa_sip->data.ip4.mask[3]);
                      FETCH_FW(flags,ipa_sip->data.ip4.flags);
                      /* Note: whether an address is flagged as default */
                      /* or vipa appear to depend on what the guest is, */
                      /* and how the interface is defined in the guest. */
                      if (0
                          || flags == IPA_SIP_DEFAULT
                          || flags == IPA_SIP_VIPA
                          || flags == IPA_SIP_TAKEOVER
                      )
                      {
                        /* Register the IPv4 address */
                        rc = register_ipv4(grp, dev, (BYTE*)ipa_sip->data.ip4.addr);
                        if (rc == -1) {          /* IP table full */
                            retcode = IPA_RC_IP_ADDR_TABLE_FULL;
                        } else if (rc == 1) {    /* IP address in table */
                            retcode = IPA_RC_IP_ADDR_ALREADY_USED;
                        } else {                 /* IP address added to table */
                            retcode = IPA_RC_SUCCESS;
                        }

                        /* We only set the interface IPv4 address if the address */
                        /* provided by the guest is different from the address   */
                        /* specified on the configuration statement.             */
                        /* Note: grp->confipaddr4 contains nulls if no address   */
                        /* was specified on the configuration statement.         */
                        if (memcmp( grp->confipaddr4, ipa_sip->data.ip4.addr, 4 ) != 0)
                        {
#if defined( OPTION_W32_CTCI )
                          if (tt32_multiple_ip_support())
                              rc = 0; // 'register_ipv4' did it for us
                          else
                          {
                              /* If the interface is already enabled/up we need to temporarily */
                              /* bring it down (disable it) so we can change the IP address    */
                              /* and then afterwards bring it back up again (enable it).       */
                              was_enabled = grp->enabled ? TRUE : FALSE;

                              if (was_enabled)
                                  VERIFY( qeth_disable_interface( dev, grp ) == 0);
#endif

#if defined( QETH_TUN_PEER4 )
                              /* register_ipv4 has configured the TUN   */
                              /* (see tun_register4); don't mistake its */
                              /* "already registered" (rc 1) for a      */
                              /* failure here.                          */
                              rc = grp->l2tap ? TUNTAP_SetDestAddr( grp->ttifname, ipaddr ) : 0;
#else
                              rc = TUNTAP_SetDestAddr( grp->ttifname, ipaddr );
#endif // defined( QETH_TUN_PEER4 )

#if defined( OPTION_W32_CTCI )
                              if (was_enabled)
                                  VERIFY( qeth_enable_interface( dev, grp ) == 0);
                          }
#endif
                          if (rc != 0)
                          {
                              char buf[64];
                              MSGBUF( buf, "TUNTAP_SetDestAddr(%s) failed", ipaddr );
                              QERRMSG( dev, grp, errno, "E", buf );
                              retcode = IPA_RC_FFFF;
                          }
                        }

                        ipadatasize = (4 + 4 + 4);
                      }
                      else
                      {
                        retcode = IPA_RC_UNSUPPORTED_SUBCMD;
                      }
                    }
#if defined( ENABLE_IPV6 )
                    else if (proto == IPA_PROTO_IPV6)
                    {
                      FETCH_FW(flags,ipa_sip->data.ip6.flags);
                      if (0
                          || flags == IPA_SIP_DEFAULT
                          || flags == IPA_SIP_VIPA
                          || flags == IPA_SIP_TAKEOVER
                      )
                      {
                        /* Register the IPv6 address */
                        rc = register_ipv6(grp, dev, (BYTE*)ipa_sip->data.ip6.addr);
                        if (rc == -1) {          /* IP table full */
                            retcode = IPA_RC_IP_ADDR_TABLE_FULL;
                        } else if (rc == 1) {    /* IP address in table */
                            retcode = IPA_RC_IP_ADDR_ALREADY_USED;
                        } else {                 /* IP address added to table */
                            retcode = IPA_RC_SUCCESS;
                        }

                        // TUNTAP_SetDestAddr issues an ioctl SIOCSIFDSTADDR request,
                        // for which there doesn't appear to be an IPv6 equivalent.
                        // The concept of peer IPv6 addresses doesn't seem to exist,
                        // presumably one is supposed to use routing.

                        ipadatasize = (16 + 16 + 4);
                      }
                    }
#endif /* defined( ENABLE_IPV6 ) */
                    else
                    {
                        retcode = IPA_RC_INVALID_IP_VERSION;
                    }

                    STORE_HW(ipa->rc,retcode);
                }
                /* end case IPA_CMD_SETIP:  0xB1 */
                break;

            case IPA_CMD_QIPASSIST:  /* 0xB2 : Query Layer-3 IP assist capability */
                {

                    strcat( dev->dev_data, ": IPA_CMD_QIPASSIST" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );                 /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    grp->ipae0 |= IPA_SETADAPTERPARMS;
                    grp->ipae4 |= IPA_SETADAPTERPARMS;
                    grp->ipae6 |= IPA_SETADAPTERPARMS;

                    STORE_HW(ipa->rc,IPA_RC_OK);

                    ipadatasize = 0;
                }
                /* end case IPA_CMD_QIPASSIST:  0xB2 */
                break;

            case IPA_CMD_SETASSPARMS:  /* 0xB3 : Set Layer-3 IP assist parameters */
                {
                MPC_IPA_SAS *ipa_sas = (MPC_IPA_SAS*)(ipa+1);
                U32 ano;
                U16 cmd;
                U16 len;
                char anoc[16];

                    FETCH_FW(ano,ipa_sas->hdr.ano);    /* Assist number */
                    FETCH_HW(cmd,ipa_sas->hdr.cmd);    /* Command code */
                    FETCH_HW(len,ipa_sas->hdr.len);    /* Length */
                    MSGBUF(anoc, " 0x%08X", ano);      /* Assist number in hex character */

                    strcat( dev->dev_data, ": IPA_CMD_SETASSPARMS" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );                   /* Prepare the contentstring */
                    switch(cmd) {
                    case IPA_SAS_CMD_START:      /* 0x0001 */
                        strcat( dev->dev_data, ": START" );            /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_STOP:       /* 0x0002 */
                        strcat( dev->dev_data, ": STOP" );             /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_CONFIGURE:  /* 0x0003 */
                        strcat( dev->dev_data, ": CONFIGURE" );        /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_ENABLE:     /* 0x0004 */
                        strcat( dev->dev_data, ": ENABLE" );           /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_0005:       /* 0x0005 */
                        strcat( dev->dev_data, ": CMD_0005" );         /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_0006:       /* 0x0006 */
                        strcat( dev->dev_data, ": CMD_0006" );         /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_0008:       /* 0x0008 */
                        strcat( dev->dev_data, ": CMD_0008" );         /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    case IPA_SAS_CMD_ARP_QUERY_STATS:  /* 0x0204 */
                        strcat( dev->dev_data, ": ARP_QUERY_STATS" );  /* Prepare the contentstring */
                        strcat( dev->dev_data, anoc );                 /* Prepare the contentstring */
                        break;
                    default:
                        {
                        char not_supp[12];
                            MSGBUF( not_supp, " (0x%04X)", cmd );
                            strcat( dev->dev_data, ": NOT SUPPORTED" );  /* Prepare the contentstring */
                            strcat( dev->dev_data, not_supp );           /* Prepare the contentstring */
                        }
                    }
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    if (proto == IPA_PROTO_IPV4) {
                        if (!(ano & grp->ipas4)) {
                            STORE_HW(ipa->rc,IPA_RC_NOTSUPP);
                            break;
                        }
                    } else if (proto == IPA_PROTO_IPV6) {
                        if (!(ano & grp->ipas6)) {
                            STORE_HW(ipa->rc,IPA_RC_NOTSUPP);
                            break;
                        }
                    } else {
                        if (!(ano & grp->ipas4)) {
                            STORE_HW(ipa->rc,IPA_RC_NOTSUPP);
                            break;
                        }
                    }

                    switch(cmd) {

                    case IPA_SAS_CMD_START:      /* 0x0001 */
                        grp->ipae4 |= ano;
                        grp->ipae6 |= ano;
                        grp->ipae0 |= ano;
                        STORE_HW(ipa_sas->hdr.rc,IPA_RC_OK);
                        STORE_HW(ipa->rc,IPA_RC_OK);
                        break;

                    case IPA_SAS_CMD_STOP:       /* 0x0002 */
                        grp->ipae4 &= (0xFFFFFFFF - ano);
                        grp->ipae6 &= (0xFFFFFFFF - ano);
                        grp->ipae0 &= (0xFFFFFFFF - ano);
                        STORE_HW(ipa_sas->hdr.rc,IPA_RC_OK);
                        STORE_HW(ipa->rc,IPA_RC_OK);
                        break;

                    case IPA_SAS_CMD_CONFIGURE:  /* 0x0003 */
                    case IPA_SAS_CMD_ENABLE:     /* 0x0004 */
                    case IPA_SAS_CMD_0005:       /* 0x0005 */
                    case IPA_SAS_CMD_0006:       /* 0x0006 */
                    case IPA_SAS_CMD_0008:       /* 0x0008 */
                        STORE_HW(ipa_sas->hdr.rc,IPA_RC_OK);
                        STORE_HW(ipa->rc,IPA_RC_OK);
                        break;

                    case IPA_SAS_CMD_ARP_QUERY_STATS:  /* 0x0204 */
                        /* The guest requests the OSA ARP-processing
                           statistics. IBM does not document the layout of
                           the counters block, so the request block is
                           returned unchanged (len + 4 bytes) with a
                           successful return code. The subcommand is only
                           honoured when the opt-in TAP transport is in
                           use, since that is the only mode in which
                           Hercules implements the ARP assist; otherwise
                           the historical behaviour (reject the
                           subcommand) is preserved. */
                        if (!grp->l2tap)
                        {
                            STORE_HW(ipa->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                            break;
                        }
                        STORE_HW(ipa_sas->hdr.rc,IPA_RC_OK);
                        STORE_HW(ipa->rc,IPA_RC_OK);
                        break;

                    default:
                    /*  STORE_HW(ipa_sas->hdr.rc,IPA_RC_UNSUPPORTED_SUBCMD);  */
                        STORE_HW(ipa->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                    }

                    ipadatasize = (len + 4);
                }
                /* end case IPA_CMD_SETASSPARMS:  0xB3 */
                break;

            case IPA_CMD_SETIPM:  /* 0xB4 : Set Layer-3 IP multicast address */
                {
                    strcat( dev->dev_data, ": IPA_CMD_SETIPM" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );              /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);

                    ipadatasize = (8 + 16);
                }
                /* end case IPA_CMD_SETIPM:  0xB4 */
                break;

            case IPA_CMD_DELIPM:  /* 0xB5 : Delete Layer-3 IP multicast address */
                {
                    strcat( dev->dev_data, ": IPA_CMD_DELIPM" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );              /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);
                }
                /* end case IPA_CMD_DELIPM:  0xB5 */
                break;

            case IPA_CMD_SETRTG:  /* 0xB6 : Set Layer-3 routing information */
                {
                    strcat( dev->dev_data, ": IPA_CMD_SETRTG" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );              /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    /* Grant the router type asked for (0 none, 1 primary,  */
                    /* 2 secondary, 3 multicast, ...): the response is a    */
                    /* copy of the request, so its type byte is echoed. A   */
                    /* reply of 0 made e.g. z/VM report itself as the       */
                    /* SECONDARY router although PRIROUTER was configured.  */
                    STORE_HW(ipa->rc,IPA_RC_OK);
                    ipadatasize = 1;
                }
                /* end case IPA_CMD_SETRTG:  0xB6 */
                break;

            case IPA_CMD_DELIP:  /* 0xB7  Delete Layer-3 IP unicast address */
                {
                MPC_IPA_SIP *ipa_sip = (MPC_IPA_SIP*)(ipa+1);
                U16  retcode;
                int  rc;
                U32  flags;

                    strcat( dev->dev_data, ": IPA_CMD_DELIP" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );             /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    retcode = IPA_RC_OK;

                    if (proto == IPA_PROTO_IPV4)
                    {
                      FETCH_FW(flags,ipa_sip->data.ip4.flags);
                      if (0
                          || flags == IPA_SIP_DEFAULT
                          || flags == IPA_SIP_VIPA
                          || flags == IPA_SIP_TAKEOVER
                      )
                      {

                        /* Unregister the IPv4 address */
                        rc = unregister_ipv4(grp, dev, (BYTE*)ipa_sip->data.ip4.addr);
                        if (rc == 1) {           /* IP address not in table */
                          retcode = IPA_RC_UNREGISTERED_ADDR;
                        } else {                 /* IP address removed from to table */
                          retcode = IPA_RC_SUCCESS;
                        }

                      }
                    }
#if defined( ENABLE_IPV6 )
                    else if (proto == IPA_PROTO_IPV6)
                    {
                      FETCH_FW(flags,ipa_sip->data.ip6.flags);
                      if (0
                          || flags == IPA_SIP_DEFAULT
                          || flags == IPA_SIP_VIPA
                          || flags == IPA_SIP_TAKEOVER
                      )
                      {

                        /* Register the IPv6 address */
                        rc = unregister_ipv6(grp, dev, (BYTE*)ipa_sip->data.ip6.addr);
                        if (rc == 1) {           /* IP address not in table */
                          retcode = IPA_RC_UNREGISTERED_ADDR;
                        } else {                 /* IP address removed from to table */
                          retcode = IPA_RC_SUCCESS;
                        }

                      }
                    }
#endif /* defined( ENABLE_IPV6 ) */
                    else
                    {
                      retcode = IPA_RC_INVALID_IP_VERSION;
                    }

                    STORE_HW(ipa->rc,retcode);
                }
                /* end case IPA_CMD_DELIP:  0xB7 */
                break;

            case IPA_CMD_SETADPPARMS:  /* 0xB8 : Set Adapter Parameters */
                {
                MPC_IPA_SAP *ipa_sap = (MPC_IPA_SAP*)(ipa+1);
                U32 cmd;

                    strcat( dev->dev_data, ": IPA_CMD_SETADPPARMS" );    /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );                     /* Prepare the contentstring */
                    FETCH_FW(cmd,ipa_sap->cmd);
                    switch(cmd) {
                    case IPA_SAP_QUERY:      /* 0x00000001 */
                        strcat( dev->dev_data, ": QUERY" );              /* Prepare the contentstring */
                        break;
                    case IPA_SAP_SETMAC:     /* 0x00000002 */
                        strcat( dev->dev_data, ": SETMAC" );             /* Prepare the contentstring */
                        {
                        SAP_SMA *sma = (SAP_SMA*)(ipa_sap+1);
                        U32 cmd;
                            FETCH_FW(cmd,sma->cmd);
                            switch(cmd) {
                            case IPA_SAP_SMA_CMD_READ:  /* 0 */
                                strcat( dev->dev_data, ": READ" );       /* Prepare the contentstring */
                                break;
//                          case IPA_SAP_SMA_CMD_REPLACE:  /* 1 */
//                              strcat( dev->dev_data, ": REPLACE" );    /* Prepare the contentstring */
//                              break;
//                          case IPA_SAP_SMA_CMD_ADD:  /* 2 */
//                              strcat( dev->dev_data, ": ADD" );        /* Prepare the contentstring */
//                              break;
//                          case IPA_SAP_SMA_CMD_DEL:  /* 4 */
//                              strcat( dev->dev_data, ": DELETE" );     /* Prepare the contentstring */
//                              break;
//                          case IPA_SAP_SMA_CMD_RESET:  /* 8 */
//                              strcat( dev->dev_data, ": RESET" );      /* Prepare the contentstring */
//                              break;
                            default:
                                {
                                char not_supp[16];
                                    MSGBUF( not_supp, " (0x%08X)", cmd );
                                    strcat( dev->dev_data, ": NOT SUPPORTED" );  /* Prepare the contentstring */
                                    strcat( dev->dev_data, not_supp );           /* Prepare the contentstring */
                                }
                            }
                        }
                        break;
//                  case IPA_SAP_SETGADR:    /* 0x00000004 */
//                      strcat( dev->dev_data, ": SETGADR" );            /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_SETFADR:    /* 0x00000008 */
//                      strcat( dev->dev_data, ": SETFADR" );            /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_SETAMODE:   /* 0x00000010 */
//                      strcat( dev->dev_data, ": SETAMODE" );           /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_SETCFG:     /* 0x00000020 */
//                      strcat( dev->dev_data, ": SETCFG" );             /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_SETCFGE:    /* 0x00000040 */
//                      strcat( dev->dev_data, ": SETCFGE" );            /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_BRDCST:     /* 0x00000080 */
//                      strcat( dev->dev_data, ": BRDCST" );             /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_OSAMSG:     /* 0x00000100 */
//                      strcat( dev->dev_data, ": OSAMSG" );             /* Prepare the contentstring */
//                      break;
//                  case IPA_SAP_SETSNMP:    /* 0x00000200 */
//                      strcat( dev->dev_data, ": SETSNMP" );            /* Prepare the contentstring */
//                      break;
                    case IPA_SAP_CARDINFO:   /* 0x00000400 */
                        strcat( dev->dev_data, ": CARDINFO" );           /* Prepare the contentstring */
                        break;
                    case IPA_SAP_PROMISC:    /* 0x00000800 */
                        strcat( dev->dev_data, ": PROMISC" );            /* Prepare the contentstring */
                        break;
//                  case IPA_SAP_SETDIAG:    /* 0x00002000 */
//                      strcat( dev->dev_data, ": SETDIAG" );            /* Prepare the contentstring */
//                      break;
                    case IPA_SAP_SETACCESS:  /* 0x00010000 */
                        strcat( dev->dev_data, ": SETACCESS" );          /* Prepare the contentstring */
                        break;
                    default:
                        {
                        char not_supp[16];
                            MSGBUF( not_supp, " (0x%08X)", cmd );
                            strcat( dev->dev_data, ": NOT SUPPORTED" );  /* Prepare the contentstring */
                            strcat( dev->dev_data, not_supp );           /* Prepare the contentstring */
                        }
                    }
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    switch(cmd) {

                    case IPA_SAP_QUERY:  /*0x00000001 */
                        {
                        SAP_QRY *qry = (SAP_QRY*)(ipa_sap+1);

                            STORE_FW(qry->nlan,0x00000001);
                            qry->lan_type = QETH_LINK_TYPE_FAST_ETH;
                            STORE_FW(qry->suppcm,IPA_SAP_SUPP);
                            STORE_FW(ipa_sap->suppcm,IPA_SAP_SUPP);
                            STORE_HW(ipa_sap->cmdlen,(sizeof(SAP_QRY)+sizeof(MPC_IPA_SAP)-8));
                            STORE_HW(ipa_sap->rc,IPA_RC_OK);
                            STORE_HW(ipa->rc,IPA_RC_OK);
                            ipadatasize = (sizeof(SAP_QRY)+sizeof(MPC_IPA_SAP));
                        }
                        break;

                    case IPA_SAP_SETMAC:  /* 0x00000002 */
                        {
                        SAP_SMA *sma = (SAP_SMA*)(ipa_sap+1);
                        U32 cmd;

                            FETCH_FW(cmd,sma->cmd);
                            switch(cmd) {

                            case IPA_SAP_SMA_CMD_READ:  /* 0 */
                                STORE_FW(sma->asize,IFHWADDRLEN);
                                STORE_FW(sma->nomacs,1);
                                memcpy(sma->addr, grp->iMAC, IFHWADDRLEN);
                                STORE_FW(ipa_sap->suppcm,IPA_SAP_SUPP);
                                STORE_FW(ipa_sap->resv004,IPA_SAP_SUPP);  /* !!!! */
                                STORE_HW(ipa_sap->cmdlen,(sizeof(SAP_SMA)+sizeof(MPC_IPA_SAP)-8));
                                STORE_HW(ipa_sap->rc,IPA_RC_OK);
                                STORE_HW(ipa->rc,IPA_RC_OK);
                                ipadatasize = (sizeof(SAP_SMA)+sizeof(MPC_IPA_SAP));
                                break;

//                          case IPA_SAP_SMA_CMD_REPLACE:  /* 1 */
//                          case IPA_SAP_SMA_CMD_ADD:  /* 2 */
//                          case IPA_SAP_SMA_CMD_DEL:  /* 4 */
//                          case IPA_SAP_SMA_CMD_RESET:  /* 8 */

                            default:
                                STORE_HW(ipa_sap->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                                STORE_HW(ipa->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                            }
                        }
                        break;

                    case IPA_SAP_CARDINFO:  /* 0x00000400 */
                        {
                        SAP_SCI *sci = (SAP_SCI*)(ipa_sap+1);
                            sci->card_type = QETH_CARD_TYPE_OSD;
                            STORE_HW(sci->port_mode,QETH_PORT_MODE_FULLDUPLEX);
                            STORE_FW(sci->port_speed,QETH_PORT_SPEED_10M);
                            STORE_FW(ipa_sap->suppcm,IPA_SAP_SUPP);
                            STORE_HW(ipa_sap->cmdlen,(sizeof(SAP_SCI)+sizeof(MPC_IPA_SAP)-8));
                            STORE_HW(ipa_sap->rc,IPA_RC_OK);
                            STORE_HW(ipa->rc,IPA_RC_OK);
                            ipadatasize = (sizeof(SAP_SCI)+sizeof(MPC_IPA_SAP));
                        }
                        break;

                    case IPA_SAP_PROMISC:  /* 0x00000800 */
                        {
                        SAP_SPM *spm = (SAP_SPM*)(ipa_sap+1);
                        U32 promisc;
                            FETCH_FW(promisc,spm->promisc);
                            grp->promisc = promisc ? MAC_TYPE_PROMISC : 0;
                            DBGTRC(dev, "  IPA_SAP_PROMISC %s",grp->promisc ? "On" : "Off");
                            STORE_HW(ipa_sap->rc,IPA_RC_OK);
                            STORE_HW(ipa->rc,IPA_RC_OK);
                        }
                        break;

                    case IPA_SAP_SETACCESS:  /* 0x00010000 */
                        STORE_HW(ipa_sap->rc,IPA_RC_OK);
                        STORE_HW(ipa->rc,IPA_RC_OK);
                        break;

                    default:
                        STORE_HW(ipa_sap->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                        STORE_HW(ipa->rc,IPA_RC_UNSUPPORTED_SUBCMD);
                    }
                }
                /* end case IPA_CMD_SETADPPARMS:  0xB8 */
                break;

            case IPA_CMD_SETDIAGASS:  /* 0xB9 : Set Layer-3 diagnostic assists */
                {
                    strcat( dev->dev_data, ": IPA_CMD_SETDIAGASS" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );                  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_OK);
                }
                /* end case IPA_CMD_SETDIAGASS:  0xB9 */
                break;

            case IPA_CMD_CREATEADDR:  /* 0xC3 : Create Layer-3 IPv6 address from Layer-2 MAC address */
                {
                BYTE *ip6 = (BYTE*)(ipa+1);

                    strcat( dev->dev_data, ": IPA_CMD_CREATEADDR" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, protoc );                  /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    /* Return the values that the guest will use to create   */
                    /* the low-order 64-bits of the IPv6 link local address. */
                    memcpy( ip6+0, grp->iMAC, IFHWADDRLEN );
                    ip6[6] = 0xFF;
                    ip6[7] = 0xFE;
                    ip6[0] |= 0x02; // FIXME: IPA_CMD_CREATEADDR: is this needed?

                    STORE_HW(ipa->rc,IPA_RC_OK);

                    ipadatasize = 8;
                }
                /* end case IPA_CMD_CREATEADDR:  0xC3 */
                break;

            default:
                {
                char cmd_not_supp[10];

                    MSGBUF( cmd_not_supp, " (0x%02X)", ipa->cmd );
                    strcat( dev->dev_data, ": NOT SUPPORTED" );  /* Prepare the contentstring */
                    strcat( dev->dev_data, cmd_not_supp );       /* Prepare the contentstring */
                    rsp_bhr->content = strdup( dev->dev_data );

                    /* Display the request MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

                    STORE_HW(ipa->rc,IPA_RC_NOTSUPP);
                }
            }
            /* end switch(ipa->cmd) */

            {
            U32  uLoselen;
            U32  uLength1;
            U32  uLength3;

                if (ipasize != SIZE_IPA || ipadatasize != -1) {
                    uLength3 = ipasize + ipadatasize;
                    uLoselen = lendata - uLength3;
                    uLength1 = rqsize - uLoselen;
                    rsp_bhr->datalen = uLength1;
                    STORE_FW( rsp_th->length, uLength1 );
                    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
                    STORE_F3( rsp_rrh->lenalda, uLength3 );
                    STORE_F3( rsp_ph->lendata, uLength3 );
                }

            }

//          ipa->iid = IPA_IID_ADAPTER | IPA_IID_REPLY;
            ipa->iid = IPA_IID_HOST;
            if (proto == IPA_PROTO_IPV4) {
                STORE_FW(ipa->ipas,grp->ipas4);
                grp->ipae4 &= grp->ipas4;
                if (lendata >= SIZE_IPA) {
                    STORE_FW(ipa->ipae,grp->ipae4);
                }
            } else if (proto == IPA_PROTO_IPV6) {
                STORE_FW(ipa->ipas,grp->ipas6);
                grp->ipae6 &= grp->ipas6;
                if (lendata >= SIZE_IPA) {
                    STORE_FW(ipa->ipae,grp->ipae6);
                }
            } else {
                STORE_FW(ipa->ipas,grp->ipas4);
                grp->ipae0 &= grp->ipas4;
                if (lendata >= SIZE_IPA) {
                    STORE_FW(ipa->ipae,grp->ipae0);
                }
            }

            // Add response buffer to chain.
            add_buffer_to_chain( &grp->idx, rsp_bhr );
            signal_idx_event( grp );
        }
        /* end case RRH_TYPE_IPA: */
        break;

    default:
        // HHC03991 "%1d:%04X %s: %s"
        WRMSG( HHC03991, "W", LCSS_DEVNUM, dev->typname,
               "Unknown RHH_TYPE_xxx" );
        net_data_trace( dev, (BYTE*)req_th, datalen, FROM_GUEST, 'I', "???", 0 );

    }
    /* end switch(req_rrh->type) */
}
/* end osa_adapter_cmd */


/*-------------------------------------------------------------------*/
/* Device Command Routine                                            */
/*-------------------------------------------------------------------*/
static void osa_device_cmd(DEVBLK *dev, MPC_IEA *iea, int ieasize)
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
OSA_BHR *rsp_bhr;
MPC_IEAR *iear;
U16 reqtype;

    /* Allocate a buffer to which the IEA will be copied */
    /* and then modified, to become the IEAR.            */
    rsp_bhr = alloc_buffer( dev, ieasize );
    if (!rsp_bhr)
        return;
    rsp_bhr->datalen = ieasize;

    /* Point to response IEAR. */
    iear = (MPC_IEAR*)((BYTE*)rsp_bhr + SizeBHR);

    /* Copy request to response buffer. */
    memcpy(iear, iea, ieasize);

    /*  The IDX_ACT_TYPE_READ and IDX_ACT_TYPE_WRITE requests & responses     */
    /*  tell the OSA adapter which of its 256 potential device addresses      */
    /*  make up the, in QETH terms, group. The IDX_ACT_TYPE_READ request      */
    /*  identifies the read device, and the IDX_ACT_TYPE_WRITE request        */
    /*  identifies the write device. Each of the requests contains a list of  */
    /*  device(s) that will be the data device(s). As QETH only supports a    */
    /*  group with a single data device, we only ever see a list with a       */
    /*  single entry. (VTAM supports up to 238 data devices in a group.) The  */
    /*  requests also contain the iea->port variable containing the OSA port  */
    /*  number, something that is of great importance to a real OSA, but      */
    /*  QETH completely ignores. The requests also contains the iea->dataset  */
    /*  variable, which I believe contains the OSA port name for non-QDIO     */
    /*  OSA's (see PUS_0A).                                                   */
    /*  Note: I said earlier that QETH ignores the iea->port variable. What   */
    /*  I should have said is that QETH ignores the variable after checking   */
    /*  that the port number is zero. The check probably should be removed.   */

    FETCH_HW(reqtype, iea->type);

    if (QETH_MULTI_DP( dev ))
    {
        /* List the data devices the request names */
        char  list[128] = "";
        char  one[8];
        BYTE* p   = (BYTE*)&iea->data;
        BYTE* end = (BYTE*)iea + ieasize;
        int   n;
        U16   ddev;

        for (n = 0; n < iea->datapath && p + 4 <= end; n++, p += 4)
        {
            FETCH_HW( ddev, p );
            MSGBUF( one, " %04X", ddev );
            STRLCAT( list, one );
        }
        dp_trace( dev, "DP IDX ACTIVATE type %04X, port %02X, %d data path(s):%s",
            reqtype, iea->port, iea->datapath, list );
    }

    switch(reqtype) {

    case IDX_ACT_TYPE_READ:

        strcat( dev->dev_data, "IDX_ACT_TYPE_READ" );  /* Prepare the contentstring */
        rsp_bhr->content = strdup( dev->dev_data );

        /* Display the request MPC_IEA, maybe. */
        DBGUPD( dev, 2, iea, ieasize, FROM_GUEST, "%s: Request", dev->dev_data );

        if((iea->port & IDX_ACT_PORT_MASK) != OSA_PORTNO)
        {
            DBGTRC(dev, "IDX_ACT_TYPE_READ: Invalid OSA Port %d",
                (iea->port & IDX_ACT_PORT_MASK));
            dev->qdio.idxstate = MPC_IDX_STATE_INACTIVE;
            break;
        }

        iear->resp &= (0xFF - IDX_RSP_RESP_MASK);
        iear->resp |= IDX_RSP_RESP_OK;
        iear->flags = (IDX_RSP_FLAGS_NOPORTREQ + IDX_RSP_FLAGS_40);
        memcpy( iear->token, grp->htissue, MPC_TOKEN_LENGTH );
        STORE_HW(iear->flevel, IDX_RSP_FLEVEL_0201);
        STORE_FW(iear->uclevel, QUCLEVEL);
        dev->qdio.idxstate = MPC_IDX_STATE_ACTIVE;
        dev->qtype = QTYPE_READ;

        break;

    case IDX_ACT_TYPE_WRITE:

        strcat( dev->dev_data, "IDX_ACT_TYPE_WRITE" );  /* Prepare the contentstring */
        rsp_bhr->content = strdup( dev->dev_data );

        /* Display the request MPC_IEA, maybe. */
        DBGUPD( dev, 2, iea, ieasize, FROM_GUEST, "%s: Request", dev->dev_data );

        memcpy( grp->gtissue, iea->token, MPC_TOKEN_LENGTH );  /* Remember guest token issuer */
        grp->ipas4 = IPA_SUPP_IPv4;
#if defined( ENABLE_IPV6 )
        grp->ipas6 = IPA_SUPP_IPv6;
#else
        grp->ipas6 = 0;
#endif
        grp->ipae0 = 0;
        grp->ipae4 = 0;
        grp->ipae6 = 0;

        if((iea->port & IDX_ACT_PORT_MASK) != OSA_PORTNO)
        {
            DBGTRC(dev, "IDX_ACT_TYPE_WRITE: Invalid OSA Port %d",
                (iea->port & IDX_ACT_PORT_MASK));
            dev->qdio.idxstate = MPC_IDX_STATE_INACTIVE;
            break;
        }

        iear->resp &= (0xFF - IDX_RSP_RESP_MASK);
        iear->resp |= IDX_RSP_RESP_OK;
        iear->flags = (IDX_RSP_FLAGS_NOPORTREQ + IDX_RSP_FLAGS_40);
        memcpy( iear->token, grp->htissue, MPC_TOKEN_LENGTH );
        STORE_HW(iear->flevel, IDX_RSP_FLEVEL_0201);
        STORE_FW(iear->uclevel, QUCLEVEL);
        dev->qdio.idxstate = MPC_IDX_STATE_ACTIVE;
        dev->qtype = QTYPE_WRITE;

        break;

    default:

        // HHC03991 "%1d:%04X %s: %s"
        WRMSG( HHC03991, "W", LCSS_DEVNUM, dev->typname,
               "Unknown IDX_ACT_TYPE_xxx" );
        net_data_trace( dev, (BYTE*)iea, ieasize, FROM_GUEST, 'I', "IEA?", 0 );

        dev->qdio.idxstate = MPC_IDX_STATE_INACTIVE;

        // Free the response buffer.
        if (rsp_bhr->content) free( rsp_bhr->content );
        free( rsp_bhr );
        rsp_bhr = NULL;

        break;
    }

    // Add response buffer to chain.
    add_buffer_to_chain( &grp->idx, rsp_bhr );
    signal_idx_event( grp );
}


/*-------------------------------------------------------------------*/
/* Raise Adapter Interrupt                                           */
/*-------------------------------------------------------------------*/
static void raise_adapter_interrupt( DEVBLK* dev )
{
    OSA_GRP* grp = (OSA_GRP*) dev->group->grp_data;

    /* Don't waste time queuing interrupts during power off sequence */
    if (sysblk.shutdown)
        return;

    /* Keep trying to OBTAIN_INTLOCK until we either succeed
       or we detect that a halt/clear subchannel was requested
       (which would cause a deadlock if we just blindly tried
       to obtain it).  Note that we test for the halt or clear
       subchannel request WITHOUT first obtaining dev->lock to
       prevent a deadlock that would occur for the same reason
       (since channel.c holds BOTH during HSCH/CSCH processing).
    */
    while (!(dev->scsw.flag2 & (SCSW2_FC_HALT | SCSW2_FC_CLEAR)))
    {
        /* Try to obtain the interrupt lock (OBTAIN_INTLOCK) */
        if (TRY_OBTAIN_INTLOCK( NULL ) == 0)
        {
            /* Interrupt lock obtained; queue the interrupt */
            OBTAIN_DEVLOCK( dev );
            {
                if (grp->debugmask & DBGQETHINTRUPT)
                    DBGTRC( dev, "Adapter Interrupt" );

                dev->pciscsw.flag2 |= SCSW2_Q | SCSW2_FC_START;
                dev->pciscsw.flag3 |= SCSW3_SC_INTER | SCSW3_SC_PEND;
                dev->pciscsw.chanstat = CSW_PCI;

                OBTAIN_IOINTQLK();
                {
                    QUEUE_IO_INTERRUPT_QLOCKED( &dev->pciioint, FALSE );
                    UPDATE_IC_IOPENDING_QLOCKED();
                }
                RELEASE_IOINTQLK();
            }
            RELEASE_DEVLOCK( dev );

            RELEASE_INTLOCK( NULL );
            return;
        }

        /* Yield to hopefully allow current intlock owner a chance
           to finish using it and release it before we try again.
        */
        sched_yield();
    }

    /* Halt/Clear Subchannel was requested for device.
       Return immediately without queuing any interrupt.
    */
}


/*-------------------------------------------------------------------*/
/* Internal function return code flags                               */
/*-------------------------------------------------------------------*/

typedef short QRC;              /* Internal function return code     */

#define QRC_SUCCESS      0      /* Successful completion             */
#define QRC_EIOERR      -1      /* Device i/o error reading/writing  */
#define QRC_ESTORCHK    -2      /* STORCHK failure (Prot Key Chk)    */
#define QRC_ENOSPC      -3      /* Out of Storage Blocks             */
#define QRC_EPKEOF      -4      /* EOF while looking for packets     */
#define QRC_EPKTYP      -5      /* Unsupported output packet type    */
#define QRC_EPKSIZ      -6      /* Output packet/frame too large     */
#define QRC_EZEROBLK    -7      /* Zero Length Storage Block         */
#define QRC_EPKSBLEN    -8      /* Packet length <-> SBALE mismatch  */
#define QRC_ESBPKCPY    -9      /* Packet copy wrong ending SBALE    */
#define QRC_ESBNOEOF   -10      /* No last Last Storage Block flag   */

#define NUM_QRCS        11      /* How many different QRCs there are */


/*-------------------------------------------------------------------*/
/* Helper function to return a QRC string                            */
/*-------------------------------------------------------------------*/
static const char* QRC2str( QRC qrc )
{
    static const char* qrctab[ NUM_QRCS ] =
    {
        "QRC_SUCCESS",          /* Successful completion             */
        "QRC_EIOERR",           /* Device i/o error reading/writing  */
        "QRC_ESTORCHK",         /* STORCHK failure (Prot Key Chk)    */
        "QRC_ENOSPC",           /* Out of Storage Blocks             */
        "QRC_EPKEOF",           /* EOF while looking for packets     */
        "QRC_EPKTYP",           /* Unsupported output packet type    */
        "QRC_EPKSIZ",           /* Output packet/frame too large     */
        "QRC_EZEROBLK",         /* Zero Length Storage Block         */
        "QRC_EPKSBLEN",         /* Packet length <-> SBALE mismatch  */
        "QRC_ESBPKCPY",         /* Packet copy wrong ending SBALE    */
        "QRC_ESBNOEOF",         /* No last Last Storage Block flag   */
    };
    return ((-qrc) >= 0 && (-qrc) < NUM_QRCS) ? qrctab[ -qrc ] : "QRC_???";
}


/*-------------------------------------------------------------------*/
/* Helper function to format error message associated with an SBALE. */
/*-------------------------------------------------------------------*/
static void Format_SBALE_ErrMsg( char* msgbuf, size_t buflen, char* fmtstr,
                                 QRC qrc, DEVBLK* dev, QDIO_SBAL *sbal,
                                 BYTE sbalk, int sb )
{
    char errmsg[256]  = {0};
    U64  sbala         = (U64)((BYTE*)sbal - dev->mainstor);
    U64  sba;
    U32  sblen;

    FETCH_DW( sba,   sbal->sbale[sb].addr   );
    FETCH_FW( sblen, sbal->sbale[sb].length );

    // "** %s **: SBAL(%d) @ %"PRIx64" [%02X]:"
    // " Addr: %"PRIx64" Len: %"PRIu32
    // " flags[0,3]: %2.2X %2.2X"

    MSGBUF( errmsg, fmtstr,

        QRC2str( qrc ), sb, sbala, sbalk,
        sba, sblen,
        sbal->sbale[sb].flags[0],
        sbal->sbale[sb].flags[3]
    );

    strlcpy( msgbuf, errmsg, buflen );
}


/*-------------------------------------------------------------------*/
/* Helper function to report errors associated with an SBALE.        */
/*-------------------------------------------------------------------*/
static QRC Return_SBALE_ERROR( QRC qrc, DEVBLK* dev, QDIO_SBAL* sbal, BYTE sbalk, int sb,
                               const char* file, int line, const char* func )
{
    char errmsg[ 256 ];

    /* Format the message text that will follow the devnum & devtype */

    Format_SBALE_ErrMsg( errmsg, sizeof( errmsg ),

        "** %s **: SBAL(%d) @ %"PRIx64" [%02X]:"
        " Addr: %"PRIx64" Len: %"PRIu32
        " flags[0,3]: %2.2X %2.2X"

        , qrc, dev, sbal, sbalk, sb
    );

    /* Now write the COMPLETE error message with devnum and devtype.

       PLEASE NOTE that we call the "fwritemsg" function directly
       instead of using the "WRMSG" macro so that it can be properly
       reported exactly WHERE the error actually occurred. */

    // HHC03985 "%1d:%04X %s: %s"
    fwritemsg( file, line, func, WRMSG_NORMAL, stdout,
        "HHC03985E " HHC03985 "\n", LCSS_DEVNUM, dev->typname, errmsg );

    return qrc;
}

/*-------------------------------------------------------------------*/
/* Helper macro to report errors associated with an SBALE.           */
/*-------------------------------------------------------------------*/
#define SBALE_ERROR(        _qrc, _dev, _sbal, _sbalk, _sb )        \
        Return_SBALE_ERROR( _qrc, _dev, _sbal, _sbalk, _sb,         \
               TRIMLOC( __FILE__ ), __LINE__, __FUNCTION__ )


/*-------------------------------------------------------------------*/
/* Helper macro to check if last SBALE fragment                      */
/*-------------------------------------------------------------------*/
#define IS_LAST_SBALE_FRAGMENT( _flag0 )                            \
    (((_flag0) & SBALE_FLAG0_FRAG_LAST) == SBALE_FLAG0_FRAG_LAST )


/*-------------------------------------------------------------------*/
/* Helper macro to check if absolutely the last SBALE                */
/*-------------------------------------------------------------------*/
#define IS_LAST_SBALE_ENTRY( _flag0 )                               \
    ((_flag0) & SBALE_FLAG0_LAST_ENTRY)


/*-------------------------------------------------------------------*/
/* Helper macro to check for logically last SBALE                    */
/*-------------------------------------------------------------------*/
#define LOGICALLY_LAST_SBALE( _flag0, _pack )                       \
    ((_pack) ? (IS_LAST_SBALE_FRAGMENT( _flag0 )                    \
            ||  IS_LAST_SBALE_ENTRY( _flag0 ))                      \
             :  IS_LAST_SBALE_ENTRY( _flag0 ))


/*-------------------------------------------------------------------*/
/* Helper macro to check for logically last SBALE    (O/P only)      */
/*-------------------------------------------------------------------*/
#define WR_LOGICALLY_LAST_SBALE( _flag0 )                           \
    LOGICALLY_LAST_SBALE( (_flag0), DDS(dev)->wrpack )


/*-------------------------------------------------------------------*/
/* Helper macro to set the SBALE fragment flags                      */
/*-------------------------------------------------------------------*/
#define SET_SBALE_FRAG( _flag0, _frag )                             \
  do {                                                              \
    (_flag0) &= ~(SBALE_FLAG0_LAST_ENTRY | SBALE_FLAG0_FRAG_MASK);  \
    (_flag0) |= (_frag);                                            \
  } while (0)


/*-------------------------------------------------------------------*/
/* Determine Layer 3 IPv4 cast type                                  */
/*-------------------------------------------------------------------*/
static inline int l3_cast_type_ipv4( BYTE* dest_addr, OSA_GRP* grp )
{
U32 dest_hbo;
U32 mask_hbo;
int i;
    FETCH_FW(dest_hbo, dest_addr);
    FETCH_FW(mask_hbo, grp->confpfxmask4);
    /* Note: why check for the loopback address? */
    if (!dest_hbo)
        return HDR3_FLAGS_NOCAST;
    if ((dest_hbo & 0xF0000000) == 0xE0000000) // 224-239 (E0-EF)
        return HDR3_FLAGS_MULTICAST;
    if ((dest_hbo & mask_hbo) == mask_hbo)
        return HDR3_FLAGS_BROADCAST;

    /* Check whether the IPv4 address is in the table. */
    for (i = 0; i < OSA_MAXIPV4; i++)
    {
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE &&
            memcmp(grp->ipaddr4[i].addr, dest_addr, 4) == 0)
        {
            return HDR3_FLAGS_UNICAST;
        }
    }
    return HDR3_FLAGS_NOTFORUS;
}


/*-------------------------------------------------------------------*/
/* Determine Layer 3 IPv6 cast type                                  */
/*-------------------------------------------------------------------*/
static inline int l3_cast_type_ipv6( BYTE* dest_addr, OSA_GRP* grp )
{
    static const BYTE dest_zero[16] = {0};
    int i;

    /* Note: why check for the any address? */
    if (memcmp( dest_addr, dest_zero, 16 ) == 0)
        return HDR3_FLAGS_NOCAST;

    if (dest_addr[0] == 0xFF)
        return HDR3_FLAGS_MULTICAST;

    /* Check whether the IPv6 address is in the table. */
    for (i = 0; i < OSA_MAXIPV6; i++)
    {
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE &&
            memcmp(grp->ipaddr6[i].addr, dest_addr, 16) == 0)
        {
            return HDR3_FLAGS_UNICAST;
        }
    }

    /* Oh dear, the IPv6 address isn't in the table. */
    return HDR3_FLAGS_NOTFORUS;
}


/*-------------------------------------------------------------------*/
/* Determine if TUN/TAP device has more packets waiting for us.      */
/* Does a 'select' on the TUN/TAP device using a zero timeout        */
/* and returns 1 if more packets are waiting or 0 (false) otherwise. */
/* Note: boolean function. Does not report errors. If the select     */
/* call fails then this function simply returns 0 = false (EOF).     */
/*-------------------------------------------------------------------*/
static BYTE more_packets( DEVBLK* dev )
{
    fd_set readset;
    struct timeval tv = {0,0};
    FD_ZERO( &readset );
    FD_SET( dev->fd, &readset );
    return (qeth_select( dev->fd+1, &readset, &tv ) > 0);
}


/*-------------------------------------------------------------------*/
/* Read one packet/frame from TUN/TAP device into dev->buf.          */
/* dev->buflen updated with length of packet/frame just read.        */
/*-------------------------------------------------------------------*/
static QRC read_packet( DEVBLK* dev, OSA_GRP *grp )
{
    int errnum;

    PTT_QETH_TRACE( "rdpack entr", dev->bufsize, 0, 0 );
    dev->buflen = TUNTAP_Read( dev->fd, dev->buf, dev->bufsize );
    errnum = errno;

    if (unlikely(dev->buflen < 0))
    {
        if (errnum == EAGAIN)
        {
            errno = EAGAIN;
            PTT_QETH_TRACE( "rdpack exit", dev->bufsize, dev->buflen, QRC_EPKEOF );
            return QRC_EPKEOF;
        }
        else
        {
            // HHC00912 "%1d:%04X %s: error reading from device %s: %d %s"
            WRMSG(HHC00912, "E", LCSS_DEVNUM,
                dev->typname, grp->ttifname, errnum, strerror( errnum ));
            errno = errnum;
            PTT_QETH_TRACE( "rdpack exit", dev->bufsize, dev->buflen, QRC_EIOERR );
            return QRC_EIOERR;
        }
    }

    if (unlikely(dev->buflen == 0))
    {
        errno = EAGAIN;
        PTT_QETH_TRACE( "rdpack exit", dev->bufsize, dev->buflen, QRC_EPKEOF );
        return QRC_EPKEOF;
    }

    /* Count packets received */
    dev->qdio.rxcnt++;

    PTT_QETH_TRACE( "rdpack exit", dev->bufsize, dev->buflen, QRC_SUCCESS );
    return QRC_SUCCESS;
}


/*-------------------------------------------------------------------*/
/* Read the waiting TUN packets and pass each one to the data device */
/* for its protocol (groups with several data devices, Layer 3 TUN). */
/*-------------------------------------------------------------------*/
static void dp_dispatch( DEVBLK* dev, OSA_GRP* grp )
{
    OSA_BHR* bhr;
    int      n, len;
    U16      u;

    for (n = 0; n < 64; n++)        /* (then let the loop go round) */
    {
        if (read_packet( dev, grp ) != QRC_SUCCESS)
            break;

        /* The IP packet's own length: drop it if the read was short, */
        /* ignore anything that trails it.                            */
        switch (dev->buf[0] >> 4)
        {
        case 4:
            if (dev->buflen < (int)sizeof(IP4FRM))
                continue;
            FETCH_HW( u, ((IP4FRM*)dev->buf)->hwTotalLength );
            len = u;
            break;
        case 6:
            if (dev->buflen < (int)sizeof(IP6FRM))
                continue;
            FETCH_HW( u, ((IP6FRM*)dev->buf)->bPayloadLength );
            len = (int)sizeof(IP6FRM) + u;
            break;
        default:
            continue;               /* neither IPv4 nor IPv6         */
        }
        if (len > dev->buflen)
            continue;

        if (!(bhr = alloc_buffer( dev, len )))
            break;
        bhr->datalen = len;
        memcpy( (BYTE*)bhr + SizeBHR, dev->buf, len );
        dp_queue_packet( dev, grp, bhr );
    }
}


/*-------------------------------------------------------------------*/
/* Write one L2/L3 packet/frame to the TUN/TAP device.               */
/*-------------------------------------------------------------------*/
static QRC write_packet( DEVBLK* dev, OSA_GRP *grp,
                         BYTE* pkt, int pktlen )
{
    int wrote, errnum;

    PTT_QETH_TRACE( "wrpack entr", 0, pktlen, 0 );
    wrote = TUNTAP_Write( dev->fd, pkt, pktlen );
    errnum = errno;

    if (likely(wrote == pktlen))
    {
        dev->qdio.txcnt++;
        PTT_QETH_TRACE( "wrpack exit", 0, pktlen, QRC_SUCCESS );
        return QRC_SUCCESS;
    }

    // HHC00911 "%1d:%04X %s: error writing to device %s: %d %s"
    WRMSG(HHC00911, "E", LCSS_DEVNUM,
        dev->typname, grp->ttifname, errnum, strerror( errnum ));
    errno = errnum;
    PTT_QETH_TRACE( "wrpack exit", 0, pktlen, QRC_EIOERR );
    return QRC_EIOERR;
}


/*==================== L2/TAP IPv4 ARP engine (opt-in 'l2tap') =====*/
/* Emulates what a real OSA-Express does in Layer-3 mode: an IP->MAC */
/* cache plus ARP request/reply on the Ethernet segment.             */
static QETH_ARP_ENTRY* arp_lookup( OSA_GRP* grp, BYTE* ip )
{
    int i;
    for (i = 0; i < QETH_ARP_MAX; i++)
        if (grp->arp[i].valid && memcmp(grp->arp[i].ip, ip, 4) == 0)
            return &grp->arp[i];
    return NULL;
}

static void arp_learn( OSA_GRP* grp, BYTE* ip, BYTE* mac )
{
    int i, slot = -1;
    for (i = 0; i < QETH_ARP_MAX; i++)
    {
        if (grp->arp[i].valid && memcmp(grp->arp[i].ip, ip, 4) == 0)
        {
            memcpy(grp->arp[i].mac, mac, IFHWADDRLEN);
            return;
        }
        if (!grp->arp[i].valid && slot < 0)
            slot = i;
    }
    if (slot < 0) slot = 0;                    /* table full: reuse    */
    memcpy(grp->arp[slot].ip,  ip,  4);
    memcpy(grp->arp[slot].mac, mac, IFHWADDRLEN);
    grp->arp[slot].valid = 1;
}

static int is_our_ipv4( OSA_GRP* grp, BYTE* ip )
{
    int i;
    if (memcmp(grp->confipaddr4, ip, 4) == 0)
        return 1;
    for (i = 0; i < OSA_MAXIPV4; i++)
        if (grp->ipaddr4[i].type == IPV4_TYPE_INUSE &&
            memcmp(grp->ipaddr4[i].addr, ip, 4) == 0)
            return 1;
    return 0;
}

/* 224.0.0.1 (all-hosts) is the multicast group a Layer-3 guest relies
   on in practice; the OSA filters every other group address away.    */
static int is_all_hosts( BYTE* ip )
{
    return (ip[0] == 224 && ip[1] == 0 && ip[2] == 0 && ip[3] == 1);
}

static int l2_is_for_us( OSA_GRP* grp, BYTE* mac )
{
    BYTE hw[IFHWADDRLEN];
    if (mac[0] & 0x01)                         /* broadcast/multicast  */
        return 1;
    if (memcmp(mac, grp->iMAC, IFHWADDRLEN) == 0)
        return 1;
    /* Accept the OSA MAC configured in the .cnf, independent of the
       tap's kernel MAC, which may not be settable in every build. */
    if (grp->tthwaddr && ParseMAC( grp->tthwaddr, hw ) == 0 &&
        memcmp(mac, hw, IFHWADDRLEN) == 0)
        return 1;
    /* Also accept any MAC registered by the guest (e.g. SETVMAC). */
    return validate_mac( mac, MAC_TYPE_ANY, grp ) ? 1 : 0;
}

static void arp_build_request( DEVBLK* dev, OSA_GRP* grp, BYTE* tgt_ip )
{
    BYTE frame[64];
    ETHFRM* e = (ETHFRM*)frame;
    BYTE* a = e->bData;
    memset( frame, 0, sizeof(frame) );
    memset( e->bDestMAC, 0xFF, IFHWADDRLEN );
    memcpy( e->bSrcMAC, grp->iMAC, IFHWADDRLEN );
    STORE_HW( e->hwEthernetType, ETH_TYPE_ARP );
    a[0] = 0x00; a[1] = 0x01;                  /* htype Ethernet       */
    a[2] = 0x08; a[3] = 0x00;                  /* ptype IPv4           */
    a[4] = 6;    a[5] = 4;
    a[6] = 0x00; a[7] = 0x01;                  /* oper = request       */
    memcpy( a+8,  grp->iMAC, IFHWADDRLEN );    /* sha                  */
    memcpy( a+14, grp->confipaddr4, 4 );       /* spa = our IP         */
    memset( a+18, 0, IFHWADDRLEN );            /* tha = 0              */
    memcpy( a+24, tgt_ip, 4 );                 /* tpa = target         */
    write_packet( dev, grp, frame, (int)sizeof(ETHFRM) + 28 );
}

static void arp_send_reply( DEVBLK* dev, OSA_GRP* grp, ETHFRM* eth )
{
    BYTE frame[64];
    ETHFRM* r = (ETHFRM*)frame;
    BYTE* a  = eth->bData;
    BYTE* ra = r->bData;
    memset( frame, 0, sizeof(frame) );
    memcpy( r->bDestMAC, a+8, IFHWADDRLEN );   /* requester MAC        */
    memcpy( r->bSrcMAC,  grp->iMAC, IFHWADDRLEN );
    STORE_HW( r->hwEthernetType, ETH_TYPE_ARP );
    ra[0] = 0x00; ra[1] = 0x01;                /* htype Ethernet       */
    ra[2] = 0x08; ra[3] = 0x00;                /* ptype IPv4           */
    ra[4] = 6;    ra[5] = 4;
    ra[6] = 0x00; ra[7] = 0x02;                /* oper = reply         */
    memcpy( ra+8,  grp->iMAC, IFHWADDRLEN );   /* sha = we             */
    memcpy( ra+14, a+24, 4 );                  /* spa = our IP asked   */
    memcpy( ra+18, a+8,  IFHWADDRLEN );        /* tha = requester      */
    memcpy( ra+24, a+14, 4 );                  /* tpa = requester IP   */
    write_packet( dev, grp, frame, (int)sizeof(ETHFRM) + 28 );
}

/* Queue an IP packet while its next-hop MAC is being resolved.
   Returns 1 when the packet was queued for a new next-hop (the caller
   must send an ARP request), 2 when the next-hop is already pending and
   another ARP request should be issued, and 0 when the packet had to be
   dropped (buffer allocation failure or retry limit reached and the
   previous entry lost).  The queue is bounded and evicts the oldest
   entry when full, so a next-hop that never answers can neither lock
   the queue nor leak its buffers. */
static int arp_queue_packet( OSA_GRP* grp, BYTE* nh, BYTE* ip, int len )
{
    int i, slot = -1, oldest = -1;
    U32 oldest_seq = 0;

    for (i = 0; i < QETH_ARP_PEND_MAX; i++)
    {
        if (grp->arppend[i].ip && memcmp( grp->arppend[i].nh, nh, 4 ) == 0)
        {
            if (grp->arppend[i].tries < QETH_ARP_RETRY_MAX)
            {
                grp->arppend[i].tries++;
                return 2;                      /* pending: repeat the ARP */
            }
            slot = i;                          /* retries exhausted: reuse */
            break;
        }
    }

    if (slot < 0)
    {
        for (i = 0; i < QETH_ARP_PEND_MAX; i++)
        {
            if (!grp->arppend[i].ip)
            {
                slot = i;
                break;
            }
            if (oldest < 0 || grp->arppend[i].seq < oldest_seq)
            {
                oldest = i;
                oldest_seq = grp->arppend[i].seq;
            }
        }
        if (slot < 0)
            slot = oldest;                     /* queue full: evict oldest */
    }

    free( grp->arppend[slot].ip );             /* (may be NULL)            */
    grp->arppend[slot].ip = (BYTE*) malloc( len );
    if (!grp->arppend[slot].ip)
    {
        grp->arppend[slot].len   = 0;
        grp->arppend[slot].tries = 0;
        return 0;
    }
    memcpy( grp->arppend[slot].ip, ip, len );
    memcpy( grp->arppend[slot].nh, nh, 4 );
    grp->arppend[slot].len   = len;
    grp->arppend[slot].tries = 0;
    grp->arppend[slot].seq   = ++grp->arpseq;
    return 1;
}

/* Resend buffered packets for a next-hop whose MAC was just learned.  */
static void arp_flush_pending( DEVBLK* dev, OSA_GRP* grp, BYTE* ip )
{
    int i;
    for (i = 0; i < QETH_ARP_PEND_MAX; i++)
    {
        QETH_ARP_ENTRY* ae;
        if (!grp->arppend[i].ip)
            continue;
        if (memcmp( grp->arppend[i].nh, ip, 4 ) != 0)
            continue;
        ae = arp_lookup( grp, ip );
        if (ae)
        {
            BYTE  frame[1600];
            int   flen = (int)sizeof(ETHFRM) + grp->arppend[i].len;
            ETHFRM *fr = (ETHFRM*)frame;
            if (flen <= (int)sizeof(frame))
            {
                memcpy( fr->bDestMAC, ae->mac, IFHWADDRLEN );
                memcpy( fr->bSrcMAC,  grp->iMAC, IFHWADDRLEN );
                STORE_HW( fr->hwEthernetType, ETH_TYPE_IP );
                memcpy( fr->bData, grp->arppend[i].ip, grp->arppend[i].len );
                write_packet( dev, grp, frame, flen );
            }
        }
        free( grp->arppend[i].ip );
        grp->arppend[i].ip    = NULL;
        grp->arppend[i].len   = 0;
        grp->arppend[i].tries = 0;
    }
}


/*-------------------------------------------------------------------*/
/* Copy data fragment into OSA queue buffer storage.                 */
/* Uses the entries from the passed Storage Block Address List to    */
/* split the fragment across several Storage Blocks as needed.       */
/*-------------------------------------------------------------------*/
/* src points to the data to be copied into the Storage Block.       */
/* rem is the src data length (how much remains to be copied).       */
/* sbal points to the Storage Block Address List for the buffer.     */
/* sbalk is the Storage Block's associated protection key.           */
/* sb is a ptr to the current SBAL Storage Block number.             */
/* frag0 is the SBALE's current first/middle fragment flag.          */
/* sboff is a ptr to the offset into the current Storage Block.      */
/* sbrem is a ptr to how much of the current Storage Block remains.  */
/*-------------------------------------------------------------------*/
static QRC copy_fragment_to_storage( DEVBLK* dev, QDIO_SBAL *sbal,
                                     BYTE sbalk, int* sb, BYTE* frag0,
                                     U32* sboff, U32* sbrem,
                                     BYTE* src, int rem )
{
    U64 sba;                            /* Storage Block Address     */
    BYTE *dst = NULL;                   /* Destination address       */
    int len;                            /* Copy length (work)        */

    /* While src bytes remain to be copied */
    while (rem > 0)
    {
        /* End of current Storage Block? */
        if (!*sbrem && *sboff)
        {
            /* Done using this Storage Block */
            STORE_FW( sbal->sbale[*sb].length, *sboff );
            STORE_FW( sbal->sbale[*sb].flags,     0   );
            SET_SBALE_FRAG( sbal->sbale[*sb].flags[0], *frag0 );

            /* Go on to next Storage Block */
            if (*sb >= (QMAXSTBK-1))
                return SBALE_ERROR( QRC_ENOSPC, dev,sbal,sbalk,*sb);
            *sb = *sb + 1;
            *frag0 = SBALE_FLAG0_FRAG_MIDDLE;
            *sboff = 0;
        }

        /* Starting a new Storage Block? */
        if (!*sboff || !dst)
        {
            /* Check the Storage Block's length and key */
            FETCH_DW(  sba,   sbal->sbale[*sb].addr   );
            FETCH_FW( *sbrem, sbal->sbale[*sb].length );
            if (!*sbrem)
                return SBALE_ERROR( QRC_EZEROBLK, dev,sbal,sbalk,*sb);
            if (STORCHK(sba,(*sbrem)-1,sbalk,STORKEY_CHANGE,dev))
                return SBALE_ERROR( QRC_ESTORCHK, dev,sbal,sbalk,*sb);
            *sbrem -= *sboff;

            /* Calculate new destination address */
            dst = (BYTE*)(dev->mainstor + sba + *sboff);
        }

        /* Continue copying data to Storage Block */
        len = min( *sbrem, (U32)rem );
        memcpy( dst, src, len );

        dst    += len;
        src    += len;
        rem    -= len;
        *sboff += len;
        *sbrem -= len;
    }

    /* PROGRAMMING NOTE: the CALLER will mark last fragment! */
    return QRC_SUCCESS;
}


/*-------------------------------------------------------------------*/
/* Copy packet/frame data from one/more OSA queue storage buffers    */
/* into DEVBLK device buffer. Uses the entries from the passed       */
/* Storage Block Address List to copy the packet/frame data which    */
/* might be split across several Storage Blocks. Stops when either   */
/* the entire output packet has been consolidated into the DEVBLK    */
/* buffer or the ending Storage Block is reached and consumed.       */
/*-------------------------------------------------------------------*/
/* sbal points to the Storage Block Address List for the buffer.     */
/* sbalk is the associated protection key for the queue buffer.      */
/* sb is a ptr to the current SBAL Storage Block number.             */
/* sbsrc is where in the first Storage Block to begin copying from.  */
/* sblen is the length of the first Storage Block minus the OSA hdr. */
/* dev->bufres holds the expected packet/frame size and dev->buflen  */
/* starts at zero. Both are updated as the copying proceeds.         */
/*-------------------------------------------------------------------*/
static QRC copy_storage_fragments( DEVBLK* dev, OSA_GRP *grp,
                                   QDIO_SBAL *sbal, BYTE sbalk,
                                   int ssb, int* sb, BYTE* sbsrc, U32 sblen )
{
    U64 sba;                            /* Storage Block Address     */
    BYTE *dst;                          /* Destination address       */
    U32 len;                            /* Copy length               */

    dst = dev->buf + dev->buflen;       /* Build destination pointer */

    /* Copy data from each Storage Block in turn until the entire
       packet/frame has been copied or we reach the ending Block. */
    while (dev->bufres > 0)
    {
        /* End of current storage block? */
        if (!sblen)
        {
            /* Is this the last storage block? */
            if (WR_LOGICALLY_LAST_SBALE( sbal->sbale[*sb].flags[0] ))
            {
                /* We have copied as much data as we possibly can but
                dev->bufres is not zero so the Storage Blocks Entries
                are wrong. THIS SHOULD NEVER OCCUR since our device
                buffer size is always set to the maximum size of 64K. */
                return SBALE_ERROR( QRC_EPKSBLEN, dev,sbal,sbalk,*sb);
            }

            /* Request interrupt if needed */
            if (sbal->sbale[*sb].flags[3] & SBALE_FLAG3_PCI_REQ)
            {
                SET_DSCI(dev,DSCI_IOCOMP);
                DDS(dev)->oqPCI = TRUE;
            }

            /* Retrieve the next storage block entry */
            if (*sb >= (QMAXSTBK-1))
                return SBALE_ERROR( QRC_ENOSPC, dev,sbal,sbalk,*sb);
            *sb = *sb + 1;

            /* Retrieve the next storage block address and length */
            FETCH_DW( sba,   sbal->sbale[*sb].addr   );
            FETCH_FW( sblen, sbal->sbale[*sb].length );

            /* Trace the output sbale, if necessary */
            if (grp->debugmask & DBGQETHSBALE)
            {
        /*  QDIO_SBALE* sbale = &sbal->sbale[*sb];  */
                DBGTRC( dev, "Output SBALE(%d-%d): Flags %02X-%02X-%02X-%02X: Data size %d (0x%04X) bytes",
                    ssb, *sb,
                    sbal->sbale[*sb].flags[0],
                    sbal->sbale[*sb].flags[1],
                    sbal->sbale[*sb].flags[2],
                    sbal->sbale[*sb].flags[3],
                    sblen, sblen );
            /*  net_data_trace( dev, (BYTE*)sbale, sizeof(QDIO_SBALE), FROM_GUEST, 'D', "SBALE ", 0 );  */
            }

            /* Check the length and the key of the storage slock */
            if (!sblen)
                return SBALE_ERROR( QRC_EZEROBLK, dev,sbal,sbalk,*sb);
            if (STORCHK( sba, sblen-1, sbalk, STORKEY_CHANGE, dev))
                return SBALE_ERROR( QRC_ESTORCHK, dev,sbal,sbalk,*sb);

            /* Point to new data source */
            sbsrc = (BYTE*)(dev->mainstor + sba);

            /* Debugging */
            if (grp->debugmask & DBGQETHDATA)
            {
            int iTraceLen = sblen;
              // HHC00981 "%1d:%04X %s: Accept data of size %d bytes from guest"
              WRMSG(HHC00981, "D", LCSS_DEVNUM, dev->typname, iTraceLen);
              if (iTraceLen > 256)
              {
                iTraceLen = 256;
                // HHC00980 "%1d:%04X %s: Data of size %d bytes displayed, data of size %d bytes not displayed"
                WRMSG(HHC00980, "D", LCSS_DEVNUM, dev->typname,
                                     iTraceLen, (sblen - iTraceLen) );
              }
              net_data_trace( dev, sbsrc, iTraceLen, FROM_GUEST, 'D', "data", 0 );
            }
        }

        /* Copying packet/frame to device from this storage block */
        len = min( (U32)dev->bufres, sblen );
        memcpy( dst, sbsrc, len );

        dst         += len;
        dev->buflen += len;
        dev->bufres -= len;
        sbsrc       += len;
        sblen       -= len;
    }

    return QRC_SUCCESS;
}


/*-------------------------------------------------------------------*/
/* Copy packet/frame from dev->buf into OSA queue buffer storage.    */
/* Uses the entries from the passed Storage Block Address List to    */
/* split the packet/frame across several Storage Blocks as needed.   */
/* dev->buflen should be set to the length of the packet/frame.      */
/*-------------------------------------------------------------------*/
/* sbal points to the Storage Block Address List for the buffer.     */
/* sb is the Storage Block number to begin processing with.          */
/* sbalk is the associated protection key for the queue buffer.      */
/* hdr points to pre-built OSA_HDR2/OSA_HDR3 and hdrlen is its size. */
/*-------------------------------------------------------------------*/
static QRC copy_packet_to_storage( DEVBLK* dev, OSA_GRP *grp,
                                   QDIO_SBAL *sbal, int sb, BYTE sbalk,
                                   BYTE* hdr, int hdrlen,
                                   BYTE* frm, int frmlen )
{
    int ssb = sb;                       /* Starting Storage Block    */
    U32 sboff = 0;                      /* Storage Block offset      */
    U32 sbrem = 0;                      /* Storage Block remaining   */
    BYTE frag0;                         /* SBALE fragment flag       */
    QRC qrc;                            /* Internal return code      */

    /* Start with the header first */
    frag0 = SBALE_FLAG0_FRAG_FIRST;
    if ((qrc = copy_fragment_to_storage( dev, sbal, sbalk,
        &sb, &frag0, &sboff, &sbrem, hdr, hdrlen )) < 0 )
        return qrc;

    /* Then copy the packet/frame */
    if ((qrc = copy_fragment_to_storage( dev, sbal, sbalk,
        &sb, &frag0, &sboff, &sbrem, frm, frmlen )) < 0 )
        return qrc;

    /* Mark last fragment */
    frag0 = SBALE_FLAG0_FRAG_LAST;
    STORE_FW( sbal->sbale[sb].length, sboff );
    STORE_FW( sbal->sbale[sb].flags,     0   );
    SET_SBALE_FRAG( sbal->sbale[sb].flags[0], frag0 );

    /* Trace the input SBALE's we consumed */
    if (grp->debugmask & DBGQETHSBALE)
    {
        int  i;
        for (i=ssb; i <= sb; i++)
        {
    /*  QDIO_SBALE* sbale = &sbal->sbale[i];  */
            FETCH_FW( sbrem, sbal->sbale[i].length );
            frag0 = sbal->sbale[i].flags[0];
            DBGTRC( dev, "Input SBALE(%d): Flags %02X-%02X-%02X-%02X: Data size %d (0x%04X) bytes",
                i,
                sbal->sbale[i].flags[0],
                sbal->sbale[i].flags[1],
                sbal->sbale[i].flags[2],
                sbal->sbale[i].flags[3],
                sbrem, sbrem );
        /*  net_data_trace( dev, (BYTE*)sbale, sizeof(QDIO_SBALE), TO_GUEST, 'D', "SBALE ", 0 );  */
        }
    }

    return QRC_SUCCESS;
}


/*-------------------------------------------------------------------*/
/* Read one L2 frame from TAP device into queue buffer storage.      */
/*-------------------------------------------------------------------*/
static QRC read_L2_packets( DEVBLK* dev, OSA_GRP *grp,
                            QDIO_SBAL *sbal, BYTE sbalk )
{
    OSA_HDR2 o2hdr;
    ETHFRM* eth;
    int mactype;
    QRC qrc;
    int sb = 0;     /* Start with Storage Block zero */
    U16  hwEthernetType;
    char cPktType[8];

    do {
        /* Find (another) frame for our MAC */
        eth = (ETHFRM*)dev->buf;
        for(;;)
        {
            if ((qrc = read_packet( dev, grp )) < 0)
                return qrc; /*(probably EOF)*/

            /* Verify the frame is being sent to us */
            if (!(mactype = validate_mac( eth->bDestMAC, MAC_TYPE_ANY, grp )))
                continue; /* (try next packet) */
            /* We found a frame being sent to our MAC */
            break;
        }

        /* Build the Layer 2 OSA header */
        memset( &o2hdr, 0, sizeof( OSA_HDR2 ));
        STORE_HW( o2hdr.pktlen, dev->buflen );
        o2hdr.id = HDR_ID_LAYER2;

        switch( mactype & MAC_TYPE_ANY ) {
        case MAC_TYPE_UNICST:
            o2hdr.flags[2] |= HDR2_FLAGS2_UNICAST;
            break;
        case MAC_TYPE_BRDCST:
            o2hdr.flags[2] |= HDR2_FLAGS2_BROADCAST;
            break;
        case MAC_TYPE_MLTCST:
            o2hdr.flags[2] |= HDR2_FLAGS2_MULTICAST;
            break;
        }

        /* Debugging */
        if (grp->debugmask & DBGQETHPACKET)
        {
            FETCH_HW( hwEthernetType, eth->hwEthernetType );

                 if (ETH_TYPE_IP   == hwEthernetType) STRLCPY( cPktType, "IPv4"    );
            else if (ETH_TYPE_IPV6 == hwEthernetType) STRLCPY( cPktType, "IPv6"    );
            else if (ETH_TYPE_ARP  == hwEthernetType) STRLCPY( cPktType, "ARP"     );
            else if (ETH_TYPE_RARP == hwEthernetType) STRLCPY( cPktType, "RARP"    );
            else if (ETH_TYPE_SNA  == hwEthernetType) STRLCPY( cPktType, "SNA"     );
            else                                      STRLCPY( cPktType, "unknown" );

            // "%1d:%04X %s: Receive frame of size %d bytes (with %s packet) from device %s"
            WRMSG( HHC00986, "D", LCSS_DEVNUM,
                dev->typname, dev->buflen, cPktType, grp->ttifname );
            net_data_trace( dev, (BYTE*) &o2hdr, sizeof( o2hdr ), TO_GUEST, 'D', "L2 hdr", 0 );
            net_data_trace( dev,    dev->buf,     dev->buflen,    TO_GUEST, 'D', "Frame ", 0 );
        }

        /* Copy header and frame to buffer storage block(s) */
        qrc = copy_packet_to_storage( dev, grp, sbal, sb, sbalk,
                                      (BYTE*) &o2hdr, sizeof( o2hdr ),
                                      dev->buf, dev->buflen );
    }
    while (qrc >= 0 && DDS(dev)->rdpack && more_packets( dev ) && ++sb < QMAXSTBK);

    /* Mark end of buffer */
    if (sb >= QMAXSTBK) sb--;
    sbal->sbale[sb].flags[0] |= SBALE_FLAG0_LAST_ENTRY;

    return qrc;
}


/*-------------------------------------------------------------------*/
/* Read one L3 packet from TUN device into queue buffer storage.     */
/*-------------------------------------------------------------------*/
static QRC read_L3_packets( DEVBLK* dev, OSA_GRP *grp,
                            QDIO_SBAL *sbal, BYTE sbalk )
{
    IP4FRM* ip4;
    IP6FRM* ip6;
    OSA_HDR3 o3hdr;
    QRC qrc;
    BYTE udp = 17;
    int sb = 0;     /* Start with Storage Block zero */
    int   iPktVer;
    int   iPktLen;
    U16   uPayLen;
    char  cPktType[8];

    do
    {
        /* Read another packet into the device buffer */
        if ((qrc = read_packet( dev, grp )) != 0)
            return qrc; /*(probably EOF)*/

        if (grp->l2tap)
        {
            ETHFRM *eth = (ETHFRM*)dev->buf;
            U16 et;
            FETCH_HW( et, eth->hwEthernetType );
            if (et == ETH_TYPE_ARP)
            {
                BYTE *a = eth->bData;
                U16 oper = (U16)(((U16)a[6] << 8) | a[7]);
                if (oper == 0x0002)                        /* reply   */
                {
                    arp_learn( grp, a+14, a+8 );           /* spa -> sha (our TX cache) */
                    arp_flush_pending( dev, grp, a+14 );   /* resend queued packets */
                }
                else if (oper == 0x0001)                   /* request */
                {
                    if (is_our_ipv4( grp, a+24 ))
                        arp_send_reply( dev, grp, eth );
                }
                /* With the IP assist active the OSA consumes ARP
                   internally; ARP frames are never passed to a Layer-3
                   guest (it has no use for them, and passing them up is
                   counted as an inbound error). */
                continue;
            }
            else if (et == ETH_TYPE_IP)
            {
                IP4FRM *ip4;
                if (!l2_is_for_us( grp, eth->bDestMAC ))
                    continue;
                /* Emulate the OSA ingress filtering: a Layer-3 guest only
                   sees frames for its own unicast addresses plus the
                   multicast groups it registered (224.0.0.1 in practice).
                   Other group/broadcast traffic belongs to the segment,
                   not to the guest. */
                if (eth->bDestMAC[0] & 0x01)
                {
                    ip4 = (IP4FRM*)eth->bData;
                    if (!is_all_hosts( (BYTE*)&ip4->lDstIP ))
                    {
                        dev->qdio.dropcnt++;
                        continue;
                    }
                }
                /* Learn the sender (IP -> MAC) so replies to this host
                   can be framed immediately (covers newly-seen peers). */
                ip4 = (IP4FRM*)eth->bData;
                arp_learn( grp, (BYTE*)&ip4->lSrcIP, eth->bSrcMAC );
                dev->buflen -= (int)sizeof(ETHFRM);
                memmove( dev->buf, dev->buf + sizeof(ETHFRM), dev->buflen );
            }
            else
                continue;
        }

        /* Build the Layer 3 OSA header */
        memset( &o3hdr, 0, sizeof( OSA_HDR3 ));
        STORE_HW( o3hdr.length, dev->buflen );
        o3hdr.id = HDR_ID_LAYER3;
//      STORE_HW( o3hdr.frame_offset, ???? ); // TSO only?
//      STORE_FW( o3hdr.token, ???? );

        /* Check the IP packet version. The first 4-bits of the     */
        /* first byte of the IP header contains the version number. */
        iPktVer = ( ( dev->buf[0] & 0xF0 ) >> 4 );
        if (iPktVer == 4)
        {
            ip4 = (IP4FRM*)dev->buf;
            STRLCPY( cPktType, " IPv4" );
            if (dev->buflen < (int)sizeof(IP4FRM))     // Size of a minimal IPv4 header
                return QRC_EPKEOF;                     // Not our packet
            FETCH_HW( uPayLen, ip4->hwTotalLength );   // Get the IPv4 packet length.
            iPktLen = uPayLen;
            if (iPktLen == dev->buflen)
            {
                // The packet length is equal to the read length.
            }
            else if (iPktLen < dev->buflen)
            {
                // The packet length is less than the read length, i.e. a complete packet
                // with trailing who knows what has been received from the tun interface.
                // This happens very, very infrequently.
                dev->buflen = iPktLen;                     // Use the packet header length
                STORE_HW( o3hdr.length, dev->buflen );
            }
            else
            {
                // The packet length is greater than the read length, i.e. an incomplete
                // packet has been received from the tun interface.
                // This has probably never happened, but ...
                return QRC_EPKEOF;  /* Not our packet */
            }
            memcpy( &o3hdr.dest_addr[12], &ip4->lDstIP, 4 );
            memcpy( o3hdr.in_cksum, ip4->hwChecksum, 2 );
            o3hdr.flags = l3_cast_type_ipv4( &o3hdr.dest_addr[12], grp );
            if (o3hdr.flags == HDR3_FLAGS_NOTFORUS)
                return QRC_EPKEOF; /* Not our packet */
            o3hdr.ext_flags = (ip4->bProtocol == udp) ? HDR3_EXFLAG_UDP : 0;
        }
        else if (iPktVer == 6)
        {
            ip6 = (IP6FRM*)dev->buf;
            STRLCPY( cPktType, " IPv6" );
            if (dev->buflen < (int)sizeof(IP6FRM))     // Size of an IPv6 header
                return QRC_EPKEOF;                     // Not our packet
            FETCH_HW( uPayLen, ip6->bPayloadLength );  // Get the IPv6 payload length.
            iPktLen = sizeof(IP6FRM) + uPayLen;        // Calculate the IPv6 packet length.
            if (iPktLen == dev->buflen)
            {
                // The packet length is equal to the read length.
            }
            else if (iPktLen < dev->buflen)
            {
                // The packet length is less than the read length, i.e. a complete packet
                // with trailing who knows what has been received from the tun interface.
                // This has never been seen to happen, but ...
                dev->buflen = iPktLen;                 // Use the packet length
                STORE_HW( o3hdr.length, dev->buflen );
            }
            else
            {
                // The packet length is greater than the read length, i.e. an incomplete
                // packet has been received from the tun interface.
                // This has probably never happened, but ...
                return QRC_EPKEOF;                     // Not our packet
            }
            memcpy( o3hdr.dest_addr, ip6->bDstAddr, 16 );
            o3hdr.flags = l3_cast_type_ipv6( o3hdr.dest_addr, grp );
            if (o3hdr.flags == HDR3_FLAGS_NOTFORUS)
                return QRC_EPKEOF; /* Not our packet */
/* ????     o3hdr.flags |= HDR3_FLAGS_PASSTHRU | HDR3_FLAGS_IPV6;    */
            o3hdr.flags |= HDR3_FLAGS_IPV6;
            o3hdr.ext_flags = (ip6->bNextHeader == udp) ? HDR3_EXFLAG_UDP : 0;
        }
        else
        {
            /* Err... not IPv4 or IPv6! */
            STRLCPY( cPktType, "" );
        }

        /* Debugging */
        if (grp->debugmask & DBGQETHPACKET)
        {
            // HHC00913 "%1d:%04X %s: Receive%s packet of size %d bytes from device %s"
            WRMSG(HHC00913, "D", LCSS_DEVNUM, dev->typname,
                            cPktType, dev->buflen, grp->ttifname );
        /*  net_data_trace( dev, (BYTE*)&o3hdr, sizeof(o3hdr), TO_GUEST, 'D', "L3 hdr", 0 );  */
            net_data_trace( dev, dev->buf, dev->buflen, TO_GUEST, 'D', "Packet", 0 );
        }

        /* Copy header and packet to buffer storage block(s) */
        qrc = copy_packet_to_storage( dev, grp, sbal, sb, sbalk,
                                      (BYTE*) &o3hdr, sizeof( o3hdr ),
                                      dev->buf, dev->buflen );
    }
    while (qrc >= 0 && DDS(dev)->rdpack && more_packets( dev ) && ++sb < QMAXSTBK);

    /* Mark end of buffer */
    if (sb >= QMAXSTBK) sb--;
    sbal->sbale[sb].flags[0] |= SBALE_FLAG0_LAST_ENTRY;

    return qrc;
}


/*-------------------------------------------------------------------*/
/* Read one L3 packet from response buffer storage.                  */
/*-------------------------------------------------------------------*/
static QRC read_l3r_buffers( DEVBLK* dev, OSA_GRP *grp,
                             QDIO_SBAL *sbal, BYTE sbalk )
{
    OSA_BHR* bhr;
    BYTE*    bufdata;
    IP4FRM*  ip4;
    IP6FRM*  ip6;
    U32      datalen, length;
    OSA_HDR3 o3hdr;
    QRC      qrc;
    BYTE     udp = 17;
    int      sb = 0;     /* Start with Storage Block zero */
    int      iPktVer;
    char     cPktType[8];

    do
    {
        /* Remove layer 3 response buffer from chain. */
        bhr = remove_buffer_from_chain( &DDS(dev)->l3r );
        if (!bhr) return QRC_EPKEOF;

        /* Point to response data and get its length. */
        bufdata = (BYTE*)bhr + SizeBHR;
        datalen = bhr->datalen;
        length = bhr->datalen;

        /* Build the Layer 3 OSA header */
        memset( &o3hdr, 0, sizeof( OSA_HDR3 ));
        STORE_HW( o3hdr.length, datalen );
        o3hdr.id = HDR_ID_LAYER3;

        /* Check the IP packet version. The first 4-bits of the     */
        /* first byte of the IP header contains the version number. */
        iPktVer = ( ( bufdata[0] & 0xF0 ) >> 4 );
        if (iPktVer == 4)
        {
            ip4 = (IP4FRM*)bufdata;
            STRLCPY( cPktType, " IPv4" );
            memcpy( &o3hdr.dest_addr[12], &ip4->lDstIP, 4 );
            memcpy( o3hdr.in_cksum, ip4->hwChecksum, 2 );
            o3hdr.flags = l3_cast_type_ipv4( &o3hdr.dest_addr[12], grp );
            if (o3hdr.flags == HDR3_FLAGS_NOTFORUS)
                length = 0; /* Not our packet */
            o3hdr.ext_flags = (ip4->bProtocol == udp) ? HDR3_EXFLAG_UDP : 0;
        }
        else if (iPktVer == 6)
        {
            ip6 = (IP6FRM*)bufdata;
            STRLCPY( cPktType, " IPv6" );
            memcpy( o3hdr.dest_addr, ip6->bDstAddr, 16 );
            o3hdr.flags = l3_cast_type_ipv6( o3hdr.dest_addr, grp );
            if (o3hdr.flags == HDR3_FLAGS_NOTFORUS)
                length = 0; /* Not our packet */
            o3hdr.flags |= HDR3_FLAGS_IPV6;
            o3hdr.ext_flags = (ip6->bNextHeader == udp) ? HDR3_EXFLAG_UDP : 0;
        }
        else
        {
            /* Err... not IPv4 or IPv6! */
            STRLCPY( cPktType, "" );
            length = 0;
        }

        if (length)
        {
            /* Debugging */
            if (grp->debugmask & DBGQETHPACKET)
            {
                // HHC00913 "%1d:%04X %s: Receive%s packet of size %d bytes from device %s"
                WRMSG(HHC00913, "D", LCSS_DEVNUM, dev->typname,
                                cPktType, datalen, "layer 3 response" );
            /*  net_data_trace( dev, (BYTE*)&o3hdr, sizeof(o3hdr), TO_GUEST, 'D', "L3 hdr", 0 );  */
                net_data_trace( dev, bufdata, datalen, TO_GUEST, 'D', "Packet", 0 );
            }

            /* Copy header and packet to buffer storage block(s) */
            qrc = copy_packet_to_storage( dev, grp, sbal, sb, sbalk,
                                          (BYTE*)&o3hdr, sizeof(o3hdr),
                                          bufdata, datalen );
        }
        else
            qrc = 0;

        /* Free layer 3 response buffer. Read is complete. */
        if (bhr->content) free( bhr->content );
        free( bhr );
    }
    while (qrc >= 0 && DDS(dev)->rdpack && DDS(dev)->l3r.firstbhr && ++sb < QMAXSTBK);

    /* Mark end of buffer */
    if (sb >= QMAXSTBK) sb--;
    sbal->sbale[sb].flags[0] |= SBALE_FLAG0_LAST_ENTRY;

    return qrc;
}


/*-------------------------------------------------------------------*/
/* Write all packets/frames in this primed buffer. Automatically     */
/* handles output packing mode by continuing to next storage Block.  */
/* sbal points to the Storage Block Address List for the buffer.     */
/* sbalk is the associated protection key for the queue buffer.      */
/*-------------------------------------------------------------------*/
static QRC write_buffered_packets( DEVBLK* dev, OSA_GRP *grp,
                                   QDIO_SBAL *sbal, BYTE sbalk )
{
    U64 sba;                            /* Storage Block Address     */
    BYTE* hdr;                          /* Ptr to OSA packet header  */
    OSA_HDR2* o2hdr;                    /* Ptr to OSA layer2 header  */
    OSA_HDR3* o3hdr;                    /* Ptr to OSA layer3 header  */
    BYTE* pkt;                          /* Ptr to packet or frame    */
    U32 sblen;                          /* Length of Storage Block   */
    int hdrlen;                         /* Length of OSA header      */
    int pktlen;                         /* Packet or frame length    */
    int sb;                             /* Storage Block number      */
    int ssb;                            /* Starting Storage Block    */
    QRC qrc;                            /* Internal return code      */
    BYTE hdr_id;                        /* OSA Header Block Id       */
    BYTE flag0;                         /* Storage Block Flag        */

    ETHFRM* eth;                        /* Ethernet frame header     */
    U16  hwEthernetType;
    int iPktVer;
    char cPktType[8];


    sb = 0;                             /* Start w/Storage Block 0   */

    do
    {
        /* Save starting Storage Block number */
        ssb = sb;

        /* Retrieve the (next) Storage Block address and length */
        FETCH_DW( sba,   sbal->sbale[sb].addr   );
        FETCH_FW( sblen, sbal->sbale[sb].length );

        /* Get pointer to OSA header */
        hdr = (BYTE*)(dev->mainstor + sba);

        /* Trace the output sbale, if necessary */
        if (grp->debugmask & DBGQETHSBALE)
        {
    /*  QDIO_SBALE* sbale = &sbal->sbale[sb];  */
            DBGTRC( dev, "Output SBALE(%d-%d): Flags %02X-%02X-%02X-%02X: Data size %d (0x%04X) bytes",
                ssb, sb,
                sbal->sbale[sb].flags[0],
                sbal->sbale[sb].flags[1],
                sbal->sbale[sb].flags[2],
                sbal->sbale[sb].flags[3],
                sblen, sblen );
        /*  net_data_trace( dev, (BYTE*)sbale, sizeof(QDIO_SBALE), FROM_GUEST, 'D', "SBALE ", 0 );  */
        }

        /* Check the length and the key of the Storage Block */
        if (!sblen)
            return SBALE_ERROR( QRC_EZEROBLK, dev,sbal,sbalk,sb);
        if (STORCHK( sba, sblen-1, sbalk, STORKEY_REF, dev ))
            return SBALE_ERROR( QRC_ESTORCHK, dev,sbal,sbalk,sb);

        /* Verify Block is long enough to hold the full OSA header.
           FIXME: there is nothing in the specs that requires the
           header to not span multiple Storage Blocks so we should
           probably support it, but at the moment we do not. */
        if (sblen < max(sizeof(OSA_HDR2),sizeof(OSA_HDR3)))
            WRMSG( HHC03983, "W", LCSS_DEVNUM,
                dev->typname, "** FIXME ** OSA_HDR spans multiple storage blocks." );

        /* Debugging */
        if (grp->debugmask & DBGQETHDATA)
        {
        int iTraceLen = sblen;
          // HHC00981 "%1d:%04X %s: Accept data of size %d bytes from guest"
          WRMSG(HHC00981, "D", LCSS_DEVNUM, dev->typname, iTraceLen);
          if (iTraceLen > 256)
          {
            iTraceLen = 256;
            // HHC00980 "%1d:%04X %s: Data of size %d bytes displayed, data of size %d bytes not displayed"
            WRMSG(HHC00980, "D", LCSS_DEVNUM, dev->typname,
                                 iTraceLen, (sblen - iTraceLen) );
          }
          net_data_trace( dev, hdr, iTraceLen, FROM_GUEST, 'D', "Data  ", 0 );
        }

        /* Determine if Layer 2 Ethernet frame or Layer 3 IP packet */
        hdr_id = hdr[0];
        switch (hdr_id)
        {
        U16 length;
        case HDR_ID_LAYER2:
        {
         /* ETHFRM* eth; */
            o2hdr = (OSA_HDR2*)hdr;
            hdrlen = sizeof(OSA_HDR2);
            pkt = hdr + hdrlen;
            FETCH_HW( length, o2hdr->pktlen );
            pktlen = length;
         /* eth = (ETHFRM*)pkt; */
            break;
        }
        case HDR_ID_LAYER3:
        {
            o3hdr = (OSA_HDR3*)hdr;
            hdrlen = sizeof(OSA_HDR3);
            pkt = hdr + hdrlen;
            FETCH_HW( length, o3hdr->length );
            pktlen = length;
            break;
        }
        case HDR_ID_TSO:
        case HDR_ID_OSN:
        default:
            return SBALE_ERROR( QRC_EPKTYP, dev,sbal,sbalk,sb);
        }

        /* Make sure the packet/frame fits in the device buffer */
        if (pktlen > dev->bufsize)
            return SBALE_ERROR( QRC_EPKSIZ, dev,sbal,sbalk,sb);

        /* Copy the actual packet/frame into the device buffer */
        sblen -= hdrlen;
        dev->bufres = pktlen;
        dev->buflen = 0;

        if ((qrc = copy_storage_fragments( dev, grp, sbal, sbalk,
                                           ssb, &sb, pkt, sblen )) < 0)
            return qrc;

        /* Save ending flag */
        flag0 = sbal->sbale[sb].flags[0];

        /* The packet/frame has been copied from the one or more SBALE */
        /* fragments to dev->buf (the device buffer), and the length   */
        /* of the packet/frame has been placed in dev->buflen.         */

        /* Initialize packet pointer and packet length */
        pkt    = dev->buf;
        pktlen = dev->buflen;

        /* I know the following looks pretty weird but it seems to be         */
        /* necessary when using IPv6 over layer 3. IPv6 uses ICMPv6 Neighbor  */
        /* Solicitation (NS) & Neighbor Advertisement (NA) to determine the   */
        /* link layer address (i.e. Ethernet MAC) for an IPv6 address. When   */
        /* the guest sends out a NS, this function sends the packet over the  */
        /* tun to the host, whereupon the host duly ignores the packet. Hence */
        /* this function, and function process_l3_icmpv6_packet, responds to  */
        /* the NS with a NA. It seems that the NA must contain a link local   */
        /* address, otherwise the guest ignores the packet. However, after    */
        /* the guest has received an NA with a link local address every IPv6  */
        /* packet from the guest is an Ethernet frame containing the IPv6     */
        /* packet. Perhaps that's how OSD's actually work? IPv6 packets to    */
        /* the guest don't need to be Ethernet frames.                        */
        /*                                                                    */
        /* Originally the whole of this section was surrounded by             */
        /* '#if defined(ENABLE_IPV6)'/'#endif'. However, implementing zLinux  */
        /* layer 3 support showed that zLinux emitted IPv4 ARP frames, which  */
        /* if sent to the tun interface upset the tun. Subsequent exposure to */
        /* layer 3 VSWITCH prompted a revamp to make checks less specific.    */
        /*                                                                    */
        if (hdr_id == HDR_ID_LAYER3)
        {
            /* Might this be a L2 Ethernet Frame? (and not an L3 IP packet?)  */
            o3hdr = (OSA_HDR3*)hdr;
            if (o3hdr->flags & HDR3_FLAGS_PASSTHRU)
            {
                eth = (ETHFRM*)pkt;
                FETCH_HW( hwEthernetType, eth->hwEthernetType );
                /* */
                if (!(o3hdr->flags & HDR3_FLAGS_IPV6))
                {
                    /* It probably is an L2 Ethernet Frame! */
                    if (hwEthernetType != ETH_TYPE_IP)
                    {
                        if (grp->l2tap)
                        {
                            /* TAP transport: forward the guest's L2 frame
                               (typically ARP) straight onto the LAN instead
                               of dropping it. */
                            qrc = write_packet( dev, grp, pkt, pktlen );
                            continue;
                        }
                        /* Can't write L2 Ethernet frame to L3 tun device! */
                        dev->qdio.dropcnt++;
                        if (grp->debugmask & DBGQETHDROP)
                        {
                        int iTraceLen = pktlen;
                            // "%1d:%04X %s: %s: Output dropped: %s"
                            WRMSG( HHC03811, "W", LCSS_DEVNUM,
                                dev->typname, grp->ttifname, "L2 frame on tun device" );
                            if (iTraceLen > 128)
                            {
                              iTraceLen = 128;
                              // HHC00980 "%1d:%04X %s: Data of size %d bytes displayed, data of size %d bytes not displayed"
                              WRMSG(HHC00980, "D", LCSS_DEVNUM, dev->typname,
                                                   iTraceLen, (pktlen - iTraceLen) );
                            }
                            net_data_trace( dev, pkt, iTraceLen, FROM_GUEST, 'D', "Drop  ", 0 );
                        }
                        continue; /* (don't write this, probably ARP, packet) */
                    }
                }
                /* Bump past L2 Ethernet header to actual L3 IP packet */
                pkt += sizeof(ETHFRM);
                pktlen -= sizeof(ETHFRM);
                /* Bump past 802.1Q header to actual L3 IP packet */
                if (hwEthernetType == ETH_TYPE_VLANTAG)
                {
                    pkt += 4;
                    pktlen -= 4;
                }
            }
        }

        /* Debugging */
        if (grp->debugmask & DBGQETHPACKET)
        {
            if (!grp->l3)
            {
                eth = (ETHFRM*) pkt;
                FETCH_HW( hwEthernetType, eth->hwEthernetType );

                     if (ETH_TYPE_IP   == hwEthernetType) STRLCPY( cPktType, "IPv4"    );
                else if (ETH_TYPE_IPV6 == hwEthernetType) STRLCPY( cPktType, "IPv6"    );
                else if (ETH_TYPE_ARP  == hwEthernetType) STRLCPY( cPktType, "ARP"     );
                else if (ETH_TYPE_RARP == hwEthernetType) STRLCPY( cPktType, "RARP"    );
                else if (ETH_TYPE_SNA  == hwEthernetType) STRLCPY( cPktType, "SNA"     );
                else                                      STRLCPY( cPktType, "unknown" );

                // HHC00985 "%1d:%04X %s: Send frame of size %d bytes (with %s packet) to device %s"
                WRMSG(HHC00985, "D", LCSS_DEVNUM, dev->typname,
                                     pktlen, cPktType, grp->ttifname );
                net_data_trace( dev, pkt, pktlen, FROM_GUEST, 'D', "Frame ", 0 );
            }
            else
            {
                iPktVer = ((pkt[0] & 0xF0) >> 4);

                     if (iPktVer == 4) STRLCPY( cPktType, " IPv4" );
                else if (iPktVer == 6) STRLCPY( cPktType, " IPv6" );
                else                   STRLCPY( cPktType, " ????" );

                // HHC00910 "%1d:%04X %s: Send%s packet of size %d bytes to device %s"
                WRMSG( HHC00910, "D", LCSS_DEVNUM,
                    dev->typname, cPktType, pktlen, grp->ttifname );
                net_data_trace( dev, pkt, pktlen, FROM_GUEST, 'D', "Packet", 0 );
            }
        }

        /* Write the packet */
        if (grp->l2tap && hdr_id == HDR_ID_LAYER3 && pktlen >= 20
            && (pkt[0] & 0xF0) == 0x40)                    /* IPv4 only */
        {
            IP4FRM* ip4 = (IP4FRM*)pkt;
            BYTE*   dip = (BYTE*)&ip4->lDstIP;             /* final destination   */
            BYTE*   nh  = dip;                             /* link-layer next hop */
            QETH_ARP_ENTRY* ae;
            int     i, onlink = 1;

            /* On-link test against the guest address/prefix; off-link
               traffic is framed to the configured gateway instead.    */
            for (i = 0; i < 4; i++)
            {
                if ((dip[i] & grp->confpfxmask4[i]) !=
                    (grp->confipaddr4[i] & grp->confpfxmask4[i]))
                { onlink = 0; break; }
            }
            if (!onlink &&
                (grp->confgateway4[0] | grp->confgateway4[1] |
                 grp->confgateway4[2] | grp->confgateway4[3]))
                nh = grp->confgateway4;

            ae = arp_lookup( grp, nh );
            if (!ae)
            {
                /* 1 = newly queued, 2 = still pending (send another
                   request), 0 = dropped (no buffer / retries spent). */
                int qr = arp_queue_packet( grp, nh, pkt, pktlen );
                if (qr)
                    arp_build_request( dev, grp, nh );
                if (qr != 1)
                    dev->qdio.dropcnt++;
                qrc = QRC_SUCCESS;
            }
            else
            {
                BYTE  frame[1600];
                int   flen = (int)sizeof(ETHFRM) + pktlen;
                ETHFRM *fr = (ETHFRM*)frame;
                if (flen <= (int)sizeof(frame))
                {
                    memcpy( fr->bDestMAC, ae->mac, IFHWADDRLEN ); /* gw MAC if off-link */
                    memcpy( fr->bSrcMAC,  grp->iMAC, IFHWADDRLEN );
                    STORE_HW( fr->hwEthernetType, ETH_TYPE_IP );
                    memcpy( fr->bData, pkt, pktlen );            /* IP dst stays final */
                    qrc = write_packet( dev, grp, frame, flen );
                }
                else { dev->qdio.dropcnt++; qrc = QRC_SUCCESS; }
            }
        }
        else if (grp->l2tap && hdr_id == HDR_ID_LAYER3)
        {
            dev->qdio.dropcnt++; qrc = QRC_SUCCESS;         /* non-IPv4: Stage 3 */
        }
#if defined( HAVE_NET_IF_UTUN_H ) && defined( ENABLE_IPV6 )
        /* macOS utun: the guest's neighbor discovery and multicast  */
        /* listener messages are for the emulated OSA, which acts as */
        /* the guest's router (see process_l3_icmpv6_packet). The    */
        /* host's point-to-point utun neither needs nor should see   */
        /* them: it would e.g. answer a NS with a second NA.         */
        else if (grp->l3 && is_ndp_or_mld( pkt, pktlen ))
        {
            if (grp->debugmask & DBGQETHPACKET)
                DBGTRC( dev, "ICMPv6 type %u handled by the OSA, not sent to %s",
                    (unsigned) locate_icmpv6( (IP6FRM*)pkt, pktlen, NULL )[0],
                    grp->ttifname );
            qrc = QRC_SUCCESS;
        }
#endif
        else
            qrc = write_packet( dev, grp, pkt, pktlen );

#if defined( ENABLE_IPV6 )

        /* Layer 3 mode? */
        if (grp->l3 && pktlen >= (int)sizeof(IP6FRM)
            && ((pkt[0] & 0xF0) >> 4) == 6)
        {
            process_l3_icmpv6_packet( dev, grp, (IP6FRM*)pkt, pktlen );
        }
#endif /* defined( ENABLE_IPV6 ) */

    }
    while (qrc >= 0 && !IS_LAST_SBALE_ENTRY( flag0 ) && ++sb < QMAXSTBK);

    if (sb < QMAXSTBK)
        return qrc;

    return SBALE_ERROR( QRC_ESBNOEOF, dev,sbal,sbalk,sb-1);
}


/*-------------------------------------------------------------------*/
/*                   Process Input Queues                            */
/*-------------------------------------------------------------------*/
/* We must go through the queues/buffers in a round robin manner     */
/* so that buffers are re-used on a LRU (Least Recently Used) basis. */
/* When no buffers are available we must keep our current position.  */
/* When a buffer becomes available we will advance to that location. */
/* When we reach the end of the buffer queue we will advance to the  */
/* next available queue. When a queue is newly enabled we start at   */
/* the beginning of the queue (this is handled in signal adapter).   */
/*-------------------------------------------------------------------*/
static void process_input_queues( DEVBLK *dev )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
U32 qmask = dev->qdio.i_qmask;          /* Queue mask                */
int sqn = dev->qdio.i_qpos;             /* Starting queue number     */
int mq = dev->qdio.i_qcnt;              /* Maximum number of queues  */
int qn = sqn;                           /* Working queue number      */
int did_read = 0;                       /* Indicates some data read  */

    PTT_QETH_TRACE( "prinq entr", 0,0,0 );

    if (dev->qdio.i_qsiga)
    {
        qmask = dev->qdio.i_qsiga;
        dev->qdio.i_qsiga = 0;
    }

    do
    {
        if(qmask & (0x80000000 >> qn))
        {
        QDIO_SLSB *slsb = (QDIO_SLSB*)(dev->mainstor + dev->qdio.i_slsbla[qn]);
        int sbn = dev->qdio.i_bpos[qn]; /* Starting buffer number    */
        int mb = QMAXBUFS;              /* Maximum number of buffers */
        int bn = sbn;                   /* Working buffer number     */
        QRC qrc;                        /* Internal return code      */

            do
            {
                if(slsb->slsbe[bn] == SLSBE_INPUT_EMPTY)
                {
                QDIO_SL *sl = (QDIO_SL*)(dev->mainstor + dev->qdio.i_sla[qn]);
                U64 sbala;              /* Storage Block Address List*/
                BYTE sk;                /* Storage Key               */

                    sk = dev->qdio.i_slk[qn];
                    FETCH_DW( sbala, sl->sbala[bn] );

                    /* Verify Storage Block Address List is accessible */
                    if(STORCHK( sbala, sizeof(QDIO_SBAL)-1, sk, STORKEY_REF, dev ))
                    {
                        DBGTRC(dev, "STORCHK Error SBALA(%llx), Key(%2.2X)", sbala, sk);
                        qrc = QRC_ESTORCHK;
                    }
                    else
                    {
                        /* Read packets into this empty buffer */
                        QDIO_SBAL *sbal = (QDIO_SBAL*)(dev->mainstor + sbala);
                        sk = dev->qdio.i_sbalk[qn];
                        did_read = 1;

                        if (grp->l3)
                        {
                            if (DDS(dev)->l3r.firstbhr)
                                qrc = read_l3r_buffers( dev, grp, sbal, sk );
                            else if (DP_DISPATCH( dev, grp ))
                                qrc = QRC_EPKEOF;   /* (see dp_dispatch) */
                            else
                                qrc = read_L3_packets( dev, grp, sbal, sk );
                        }
                        else
                            qrc = read_L2_packets( dev, grp, sbal, sk );

                        /* Mark the buffer as having been completed */
                        if (qrc >= 0)
                        {
                            if (grp->debugmask & DBGQETHQUEUES)
                                DBGTRC(dev, "Input Queue(%d) Buffer(%d)", qn, bn);

                            slsb->slsbe[bn] = SLSBE_INPUT_COMPLETED;
                            ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.i_slsbla[qn], (STORKEY_REF | STORKEY_CHANGE) );
                            SET_DSCI(dev,DSCI_IOCOMP);
                            DDS(dev)->iqPCI = TRUE;
                            PTT_QETH_TRACE( "prinq OK", qn,bn,qrc );
                            return;
                        }
                        else if (qrc == QRC_EPKEOF)
                        {
                            /* We didn't find any packets/frames meant
                            for us (perhaps the destination MAC or IP
                            addresses didn't match) so just return. */
                            PTT_QETH_TRACE( "*prcinq EOF", qn,bn,qrc );
                            return;   /* (nothing for us to do) */
                        }
                    }

                    /* Handle errors here since both read_L2_packets
                       and read_L3_packets may also return an error */
                    if (qrc < 0)
                    {
                        slsb->slsbe[bn] = SLSBE_ERROR;
                        ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.i_slsbla[qn], (STORKEY_REF | STORKEY_CHANGE) );
                        SET_ALSI(dev,ALSI_ERROR);
                        DDS(dev)->iqPCI = TRUE;
                        PTT_QETH_TRACE( "*prcinq ERR", qn,bn,qrc );
                        return;
                    }

                } /* end if (SLSBE_INPUT_EMPTY) */

                /* Go on to the next buffer... */
                if(++bn >= mb)
                    bn = 0;
            }
            while ((dev->qdio.i_bpos[qn] = bn) != sbn);

        } /* end if(qmask & (0x80000000 >> qn)) */

        /* Go on to the next queue... */
        if(++qn >= mq)
            qn = 0;
    }
    while ((dev->qdio.i_qpos = qn) != sqn);

    /* PROGRAMMING NOTE: If we did not actually perform a read
       from the tuntap device in the logic above, then we need
       to do so here at this time. We were called for a reason.
       There are supposedly packets to be read but since we did
       not attempt to read any of them we need to do so at this
       time. Failure to do this causes ACTIVATE QUEUES to call
       us continuously, over and over and over again and again
       and again, because its 'select' function still indicates
       that the socket still has unread data waiting to be read.
    */
    if (!did_read && DP_DISPATCH( dev, grp ))
    {
        /* Our packets wait on our chain (see dp_dispatch), and the */
        /* TUN is not ours to read here.                            */
        DDS(dev)->iqPCI = TRUE;
    }
    else if (!did_read && more_packets( dev ))
    {
        char buff[4096];
        int packet_len = TUNTAP_Read( grp->ttfd, buff, sizeof( buff ));
        if (packet_len)
        {
            dev->qdio.dropcnt++;
            PTT_QETH_TRACE( "*prcinq drop", qmask, 0, 0 );
            if (grp->debugmask & DBGQETHDROP)
            {
                // "%1d:%04X %s: %s: Input dropped: %s"
                WRMSG( HHC03810, "W", LCSS_DEVNUM,
                    dev->typname, grp->ttifname, "No available buffers" );
            }
        }
        /* No available/empty Input Queues were to be found */
        /* Wake up the program so it can process its queues */
        DDS(dev)->iqPCI = TRUE;
    }

    PTT_QETH_TRACE( "prinq exit", 0,0,0 );
}
/* end process_input_queues */


/*-------------------------------------------------------------------*/
/*                  Process Output Queues                            */
/*                                                                   */
/* Note: This function is called twenty times per second (see the    */
/* OSA_TIMEOUTUS value).                                             */
/*-------------------------------------------------------------------*/
static void process_output_queues( DEVBLK *dev )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
U32 qmask = dev->qdio.o_qmask;          /* Queue mask                */
int sqn = dev->qdio.o_qpos;             /* Starting queue number     */
int mq = dev->qdio.o_qcnt;              /* Maximum number of queues  */
int qn = sqn;                           /* Working queue number      */
int found_buff = 0;                     /* Found primed O/P buffer   */

    PTT_QETH_TRACE( "proutq entr", 0,0,0 );

    if (dev->qdio.o_qsiga)
    {
        qmask = dev->qdio.o_qsiga;
        dev->qdio.o_qsiga = 0;
    }

    do
    {
        if(qmask & (0x80000000 >> qn))
        {
        QDIO_SLSB *slsb = (QDIO_SLSB*)(dev->mainstor + dev->qdio.o_slsbla[qn]);
        int sbn = dev->qdio.o_bpos[qn]; /* Starting buffer number    */
        int mb = QMAXBUFS;              /* Maximum number of buffers */
        int bn = sbn;                   /* Working buffer number     */

            do
            {
                if(slsb->slsbe[bn] == SLSBE_OUTPUT_PRIMED)
                {
                QDIO_SL *sl = (QDIO_SL*)(dev->mainstor + dev->qdio.o_sla[qn]);
                U64 sbala;              /* Storage Block Address List*/
                BYTE sk;                /* Storage Key               */
                QRC qrc;                /* Internal return code      */

                    if (grp->debugmask & DBGQETHQUEUES)
                        DBGTRC(dev, "Output Queue(%d) Buffer(%d)", qn, bn);

                    found_buff = 1;
                    sk = dev->qdio.o_slk[qn];
                    FETCH_DW( sbala, sl->sbala[bn] );

                    /* Verify Storage Block Address List is accessible */
                    if(STORCHK( sbala, sizeof(QDIO_SBAL)-1, sk, STORKEY_REF, dev ))
                    {
                        DBGTRC(dev, "STORCHK Error SBALA(%llx), Key(%2.2X)", sbala, sk);
                        qrc = QRC_ESTORCHK;
                    }
                    else
                    {
                        /* Write packets from this primed buffer */
                        QDIO_SBAL *sbal = (QDIO_SBAL*)(dev->mainstor + sbala);

                        sk = dev->qdio.o_sbalk[qn];

                        if ((qrc = write_buffered_packets( dev, grp, sbal, sk )) >= 0)
                            slsb->slsbe[bn] = SLSBE_OUTPUT_COMPLETED;
                    }

                    /* Packets written or an error has occurred */
                    ARCH_DEP( or_dev_4K_storage_key )( dev, dev->qdio.o_slsbla[qn], (STORKEY_REF | STORKEY_CHANGE) );

                    /* Handle errors */
                    if (qrc < 0)
                    {
                        slsb->slsbe[bn] = SLSBE_ERROR;
                        SET_ALSI(dev,ALSI_ERROR);
                        DDS(dev)->oqPCI = TRUE;
                        PTT_QETH_TRACE( "*proutq ERR", qn,bn,qrc );
                        return;
                    }

                } /* end if(SLSBE_OUTPUT_PRIMED) */

                /* Go on to the next buffer... */
                if(++bn >= mb)
                    bn = 0;
            }
            while ((dev->qdio.o_bpos[qn] = bn) != sbn);

        } /* end if(qmask & (0x80000000 >> qn)) */

        /* Go on to the next queue... */
        if(++qn >= mq)
            qn = 0;
    }
    while ((dev->qdio.o_qpos = qn) != sqn);

    if (!found_buff)
        PTT_QETH_TRACE( "*proutq EOF", qmask,0,0 );

    PTT_QETH_TRACE( "proutq exit", 0,0,0 );
}
/* end process_output_queues */

/*-------------------------------------------------------------------*/
/* Halt or Clear QETH "read" device...                               */
/*-------------------------------------------------------------------*/
static void qeth_halt_read_device( DEVBLK* dev, OSA_GRP* grp )
{
    obtain_lock( &grp->qlock );
    {
        /* Is read device still active? */
        DBGTRC( dev, "Halt read device: Active %s (%d)",
                                        (dev->qdio.idxstate == MPC_IDX_STATE_ACTIVE) ? "true" : "false",
                                        dev->qdio.idxstate );
        if (dev->qdio.idxstate == MPC_IDX_STATE_ACTIVE)
        {
            DBGTRC( dev, "Halting read device" );
            {
                /* Ask, then wait for, the READ CCW loop to exit */
                PTT_QETH_TRACE( "b4 halt read", 0,0,0 );
                dev->qdio.idxstate = MPC_IDX_STATE_HALTING;

                /* PROGRAMMING NOTE: we SIGNAL the "read" condition
                   but WAIT for the "halt" condition because the 0x02
                   READ CCW logic function may be stuck in its loop
                   waiting for the "read" condition to be signalled
                   before it can wake up and notice it's been asked
                   to halt. Once it notices it can signal the "halt"
                   condition to let us know it has halted.
                */
                signal_condition( &grp->q_idxrt_cond );
                wait_condition( &grp->q_hread_cond, &grp->qlock );
                unregister_all_ipv4( grp );
                unregister_all_ipv6( grp );
                unregister_all_mac( grp );
                PTT_QETH_TRACE( "af halt read", 0,0,0 );
            }
            DBGTRC( dev, "Read device halted" );
        }
    }
    release_lock( &grp->qlock );
}

/*-------------------------------------------------------------------*/
/* Halt or Clear QETH "data" device...                               */
/*-------------------------------------------------------------------*/
static void qeth_halt_data_device( DEVBLK* dev, OSA_GRP* grp )
{
    OSA_PIME pime;

    obtain_lock( &grp->qlock );
    {
        /* Is data device still active? */
        DBGTRC( dev, "Halt data device: Active %s (%d)",
                                        (dev->qdio.acqstate == ACQ_STATE_ACTIVE) ? "true" : "false",
                                        dev->qdio.acqstate );
        if (dev->qdio.acqstate == ACQ_STATE_ACTIVE)
        {
            DBGTRC( dev, "Halting data device" );
            {
                /* Ask, then wait for, the Activate Queues loop to exit */
                PTT_QETH_TRACE( "b4 halt data", 0,0,0 );
                memset(&pime, 0, sizeof(OSA_PIME));
                pime.length = 2;
                pime.signal = QDSIG_HALT;
                VERIFY( qeth_write_pipe( DDS(dev)->ppfd[1], &pime ) == 2);
                /* (Other data devices' halts signal this too) */
                do wait_condition( &grp->q_hdata_cond, &grp->qlock );
                while (dev->qdio.acqstate == ACQ_STATE_ACTIVE);
                dev->scsw.flag2 &= ~SCSW2_Q;
#if defined( OPTION_W32_CTCI )
                /* If the interface is still enabled/up we need to */
                /* bring it down (disable it) to avoid "late" I/O  */
                if (grp->enabled)
                    VERIFY( qeth_disable_interface( dev, grp ) == 0);
#endif
                PTT_QETH_TRACE( "af halt data", 0,0,0 );
            }
            DBGTRC( dev, "Data device halted" );
        }
    }
    release_lock (&grp->qlock );
}

/*-------------------------------------------------------------------*/
/*       QETH Halt or Clear Subchannel Asynchronous Thread           */
/*-------------------------------------------------------------------*/
/* This thread is created by the below qeth_halt_or_clear function   */
/* which itself is called by channel.c in response to a HSCH (Halt   */
/* Subchannel) or CSCH (Clear Subchannel) instruction.  Upon entry,  */
/* no locks are held, but both intlock and devlock are then obtained */
/* and held for the duration of the actual halt/clear processing.    */
/*-------------------------------------------------------------------*/
static void*  qeth_halt_or_clear_thread( void* arg)
{
    DEVBLK*      dev  = (DEVBLK*) arg;
    OSA_GRP*     grp  = (OSA_GRP*) dev->group->grp_data;
    const char*  hoc  = str_HOC( dev->hoc );
    const char*  qtype;

    // If we're being called asynchronously in a separate thread
    // (normal case), we need to obtain and release both locks
    // ourselves. Else if we were called synchronously/directly,
    // both locks are already being held by the caller, so we
    // must NOT try obtaining or releasing EITHER lock as they
    // are already held.

    if (!dev->synchalt)
    {
        OBTAIN_INTLOCK( NULL );
        OBTAIN_DEVLOCK( dev  );
    }
    {
        switch (dev->qtype)
        {
            case 0:     // guest OSA/QETH open/initialization...
            {
                qtype = "this";

                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "recognized", qtype );
                {
                    // (qtype not assigned yet; do nothing)
                }
                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "completed", qtype );
            }
            break;

            case QTYPE_READ:
            {
                qtype = "Read";

                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "recognized", qtype );
                {
                    qeth_halt_read_device( dev, grp );
                }
                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "completed", qtype );
                }
            break;

            case QTYPE_WRITE:
            {
                qtype = "Write";

                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "recognized", qtype );
                {
                    // (nothing to do!)
                }
                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "completed", qtype );
            }
            break;

            case QTYPE_DATA:
            {
                qtype = "Data";

                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "recognized", qtype );
                {
                    qeth_halt_data_device( dev, grp );
                }
                // "%1d:%04X %s: %s %s for %s device"
                WRMSG( HHC00905, "I", LCSS_DEVNUM, dev->typname, hoc, "completed", qtype );
            }
            break;

            default: // (should never occur!)
            {
                BREAK_INTO_DEBUGGER();
            }
            break;
        }

        /* Halt/Clear request completed */
        dev->halting = 0;
    }
    if (!dev->synchalt)
    {
        RELEASE_DEVLOCK( dev  );
        RELEASE_INTLOCK( NULL );
    }
    return NULL;
}

/*-------------------------------------------------------------------*/
/*                  QETH Halt or Clear Subchannel                    */
/*-------------------------------------------------------------------*/
/* This function is called by channel.c in response to a HSCH (Halt  */
/* Subchannel) or CSCH (Clear Subchannel) instruction.  Upon entry,  */
/* both INTLOCK (sysblk.intlock) and dev->lock are held. The actual  */
/* halt/clear processing is performed in an asynchronous thread so   */
/* that this function can return as soon as possible so that it can  */
/* release both locks as soon as possible.                           */
/*-------------------------------------------------------------------*/
static void qeth_halt_or_clear( DEVBLK* dev )
{
    /* Halt/Clear is not needed if the device isn't busy
       or a previous Halt/Clear request hasn't finished. */
    if (!dev->busy || dev->halting)
    {
        /* Skip scary warning message for just simple device resets */
        if (dev->hoc != HOC_RESET)
        {
            const char* hoc = str_HOC( dev->hoc );
            const char* qtype = (QTYPE_READ  == dev->qtype) ? "read"
                              : (QTYPE_WRITE == dev->qtype) ? "write"
                              : (QTYPE_DATA  == dev->qtype) ? "data"
                              :                               "qeth";

            // "%1d:%04X %s: %s %s for %s device"
            WRMSG( HHC00905, "W", LCSS_DEVNUM, dev->typname, hoc, "skipped", qtype );
        }
    }
    else // (dev->busy && !dev->halting): Halt/Clear needed
    {
        /* PROGRAMMING NOTE: we do the actual Halt/Clear processing
           asynchronously in a separate thread because that's the way
           the Principles of Operation says it should be done. This
           allows the HSCH/CSCH instruction to more quickly complete.
        */
        int  rc;
        TID  tid;
        char thread_name[16];

        MSGBUF( thread_name, "%1d:%04X q_hltclr", LCSS_DEVNUM );

        dev->halting = 1; // (indicate halt/clear request in progress)

        rc = create_thread( &tid, DETACHED, qeth_halt_or_clear_thread, dev, thread_name );
        if (rc)
        {
            // "create_thread( \"%s\" ) error: %s"
            WRMSG( HHC00103, "E", thread_name, strerror( rc ));

            /* No choice but to call it directly! */
            dev->synchalt = 1;
            {
                // "%1d:%04X: Calling \"%s\" directly!"
                WRMSG( HHC00104, "W", LCSS_DEVNUM, "qeth_halt_or_clear_thread" );

                qeth_halt_or_clear_thread( dev );
            }
            dev->synchalt = 0;
        }
    }
}

/*-------------------------------------------------------------------*/
/* Read Configuration Data function                                  */
/*-------------------------------------------------------------------*/
static int qeth_read_configuration_data( DEVBLK* dev, BYTE* buffer, int bufsz )
{
    int   copylen;
    BYTE  work[ sizeof( configuration_data ) ];

    NED *dev_ned = (NED*)&work[0];  /* Device NED is first       */
    NED *ctl_ned = dev_ned + 1;     /* Control Unit NED is next  */
    NED *tkn_ned = ctl_ned + 1;     /* Token NED is last NED     */
    NEQ *gen_neq = (NEQ*)tkn_ned+1; /* General NEQ always last   */
    DEVBLK *cua;                    /* Our Control Unit device   */

    /* Copy configuration data from template */
    memcpy (work, configuration_data, sizeof( work ));

    /* The first device in the group is the control unit */
    cua = dev->group->memdev[0];

    /* Insert the Channel Path ID (CHPID) into all of the NEDs */
    dev_ned->tag[0] = dev->pmcw.chpid[0];
    ctl_ned->tag[0] = cua->pmcw.chpid[0];
    tkn_ned->tag[0] = cua->pmcw.chpid[0];

    /* Insert the device's device number into its device NED. */
    dev_ned->tag[1] = dev->devnum & 0xFF;

    /* Insert the control unit address into the General NEQ */
    gen_neq->iid[0] = cua->pmcw.chpid[0];
    gen_neq->iid[1] = cua->devnum & 0xFF;

    /* Finally, copy the work area into the caller's buffer */
    copylen = bufsz < (int) sizeof( work ) ? bufsz : (int) sizeof( work );
    memcpy( buffer, work, copylen );

    /* Return to them the number of bytes we provided */
    return copylen;
}

/*-------------------------------------------------------------------*/
/* Initialize the device handler                                     */
/*-------------------------------------------------------------------*/
static int qeth_init_handler( DEVBLK *dev, int argc, char *argv[] )
{
OSA_GRP *grp;
int groupsize = OSA_GROUP_SIZE;
int grouped = 0;
int i;
int retcode = 0;
U32 mask4;

    // Initialize locking for the tokens, if necessary.
    if (!TokenLockInitialized)
    {
        TokenLockInitialized = TRUE;
        initialize_lock( &TokenLock );
    }

    /* A statement naming more than three devices, e.g. 0400-0403, */
    /* defines one group with more than one data device.            */
    if (dev->totconfdev > groupsize)
        groupsize = min( dev->totconfdev, OSA_MAX_GROUP_SIZE );

    if (!dev->group)
    {
        /* This code is executed for each device in the group. */


        memset( dev->sense,        0,       sizeof( dev->sense     ));
        memcpy( dev->devid, sense_id_bytes, sizeof( sense_id_bytes ));

        dev->rcd         =  &qeth_read_configuration_data;
        dev->numsense    =  32;
        dev->numdevid    =  sizeof( sense_id_bytes );
        dev->devtype     =  dev->devid[1] << 8 | dev->devid[2];
        dev->chptype[0]  =  CHP_TYPE_OSD;
        dev->pmcw.flag4 |=  PMCW4_Q;
        dev->fd          =  -1;

        /* Setting dev->bufsize = 0xFFFF causes, on return to attach_device */
        /* in config.c, storage of size 0xFFFF bytes to be obtained, and    */
        /* the storage address to be placed in dev->buf. The storage is     */
        /* used to receive data from the TUNTAP interface, so 0xFFFF is     */
        /* effectively the largest MTU that could ever be used by QETH.     */

        dev->bufsize = 0xFFFF;    /* maximum packet/frame size */

        if (!(grouped = group_device( dev, groupsize )) && !dev->member)
        {
            char buf[32];

            /* This code is executed for the first device in the group. */

            dev->group->grp_data = grp = malloc( sizeof( OSA_GRP ));
            memset( grp, 0, sizeof( OSA_GRP ));

            initialize_condition( &grp->q_idxrt_cond );
            initialize_condition( &grp->q_hread_cond );
            initialize_condition( &grp->q_hdata_cond );

            initialize_lock( &grp->qlock );
            MSGBUF( buf,    "&grp->qlock %1d:%04X",       LCSS_DEVNUM );
            set_lock_name(   &grp->qlock, buf );

            initialize_lock( &grp->idx.lockbhr );
            MSGBUF( buf,    "&grp->idx.lockbhr %1d:%04X", LCSS_DEVNUM );
            set_lock_name(   &grp->idx.lockbhr, buf );


            obtain_lock( &TokenLock );                        // Obtain the tokens lock
            STORE_FW( grp->htissue, uTokenIssuerRm );         // Get the token
            uTokenIssuerRm += INCREMENT_TOKEN;                // Increment the token
//          STORE_FW( grp->htcmfilt, uTokenCmFilter );        // Copy the token
//          uTokenCmFilter += INCREMENT_TOKEN;                // Increment the token
//          STORE_FW( grp->htcmconn, uTokenCmConnection );    // Copy the token
//          uTokenCmConnection += INCREMENT_TOKEN;            // Increment the token
//          STORE_FW( grp->htulpfilt, uTokenUlpFilter );      // Copy the token
//          uTokenUlpFilter += INCREMENT_TOKEN;               // Increment the token
//          STORE_FW( grp->htulpconn, uTokenUlpConnection );  // Copy the token
//          uTokenUlpConnection += INCREMENT_TOKEN;           // Increment the token
            release_lock( &TokenLock );                       // Release the tokens lock

            /* Any member can become a data device: each gets its own */
            /* input buffer chain and ACTIVATE QUEUES signalling pipe. */
            /* Check your return codes, Jan. */

            for (i = 0; i < groupsize; i++)
            {
                OSA_DDS* dds = &grp->dds[i];

                initialize_lock( &dds->l3r.lockbhr );
                MSGBUF( buf,    "&grp->dds[%d].l3r.lockbhr %1d:%04X", i, LCSS_DEVNUM );
                set_lock_name(   &dds->l3r.lockbhr, buf );

                VERIFY( !create_pipe( dds->ppfd ));

                /* Set NON-Blocking mode (i.e. disable blocking mode) */

                VERIFY( socket_set_blocking_mode( dds->ppfd[0], 0 ) == 0);
                VERIFY( socket_set_blocking_mode( dds->ppfd[1], 0 ) == 0);
            }

            /* Set defaults */

            grp->ttdev = strdup( DEF_NETDEV );
            grp->ttfd  = -1;

        }
        else
            /* This code is executed for the second and subsequent devices in the group. */
            grp = dev->group->grp_data;
    }
    else
        /* This code is not executed. ??? */
        grp = dev->group->grp_data;

    /*-----------------------------------------------------------*/
    /* PROCESS ALL COMMAND LINE OPTIONS HERE.                    */
    /* Each device in the group will execute this loop.          */
    /*-----------------------------------------------------------*/
    /*                                                           */
    /* NOTE: The following configuration statement:              */
    /*                                                           */
    /*    0800-0802 QETH mtu 1492 ipaddr 192.168.2.1 debug       */
    /*                                                           */
    /* results in exactly the same QETH group as the following   */
    /* configuration statements:                                 */
    /*                                                           */
    /*    0802 QETH mtu 1492                                     */
    /*    0800 QETH ipaddr 192.168.2.1                           */
    /*    0801 QETH debug                                        */
    /*                                                           */
    /* This is either a bug or a design feature, depending       */
    /* on your point of view.                                    */
    /*                                                           */
    /*-----------------------------------------------------------*/

    /* PROGRAMMING NOTE: argument validation is deferred until the
       group is complete. Thus the below argument processing loop
       just saves the argument values but doesn't validate them. */

    for (i=0; i < argc; i++)
    {
        if (!strcasecmp("iface",argv[i]) && (i+1) < argc)
        {
            free( grp->ttdev );
            grp->ttdev = strdup(argv[++i]);
            continue;
        }
#if !defined( OPTION_W32_CTCI )
        else if(!strcasecmp("ifname",argv[i]) && (i+1) < argc)
        {
            STRLCPY( grp->ttifname, argv[++i] );
            continue;
        }
#endif
        else if(!strcasecmp("hwaddr",argv[i]) && (i+1) < argc)
        {
            free( grp->tthwaddr );
            grp->tthwaddr = strdup(argv[++i]);
            continue;
        }
        else if(!strcasecmp("ipaddr",argv[i]) && (i+1) < argc)
        {
            char  *slash, *prfx;
            slash = strchr( argv[i+1], '/' );  /* Point to slash character */
            if (slash) {                       /* If there is a slash      */
                slash[0] = 0;                  /* Replace slash with null  */
                prfx = slash + 1;              /* Point to prefix size     */
                free( grp->ttpfxlen );
                grp->ttpfxlen = strdup(prfx);
            }
            free( grp->ttipaddr );
            grp->ttipaddr = strdup(argv[++i]);
            continue;
        }
        else if(!strcasecmp("netmask",argv[i]) && (i+1) < argc)
        {
            free( grp->ttnetmask );
            grp->ttnetmask = strdup(argv[++i]);
            continue;
        }
        else if(!strcasecmp("gateway",argv[i]) && (i+1) < argc)
        {
            free( grp->ttgateway );
            grp->ttgateway = strdup(argv[++i]);
            continue;
        }
#if defined( ENABLE_IPV6 )
        else if(!strcasecmp("ipaddr6",argv[i]) && (i+1) < argc)
        {
            char  *slash, *prfx;
            free( grp->ttipaddr6 );
            free( grp->ttpfxlen6 );
            slash = strchr( argv[i+1], '/' );  /* Point to slash character */
            if (slash) {                       /* If there is a slash      */
                prfx = slash + 1;              /* Point to prefix size     */
                slash[0] = 0;                  /* Replace slash with null  */
            }
            else {
                prfx = "128";
            }
            grp->ttpfxlen6 = strdup(prfx);
            grp->ttipaddr6 = strdup(argv[++i]);
            continue;
        }
#endif /* defined( ENABLE_IPV6 ) */
        else if(!strcasecmp("mtu",argv[i]) && (i+1) < argc)
        {
            free( grp->ttmtu );
            grp->ttmtu = strdup(argv[++i]);
            continue;
        }
        else if(!strcasecmp("chpid",argv[i]) && (i+1) < argc)
        {
            free( grp->ttchpid );
            grp->ttchpid = strdup(argv[++i]);
            continue;
        }
        else if (!strcasecmp("debug",argv[i]))
        {
            grp->debugmask = DBGQETHPACKET+DBGQETHDATA+DBGQETHUPDOWN;
            continue;
        }
        else if (!strcasecmp("debugpacket",argv[i]))
        {
            grp->debugmask |= DBGQETHPACKET;
            continue;
        }
        else if (!strcasecmp("debugdata",argv[i]))
        {
            grp->debugmask |= DBGQETHDATA;
            continue;
        }
        else if (!strcasecmp("debugupdown",argv[i]))
        {
            grp->debugmask |= DBGQETHUPDOWN;
            continue;
        }
        else if(!strcasecmp("nodebug",argv[i]))
        {
            grp->debugmask = 0;
            continue;
        }
        else if (!strcasecmp("tap",argv[i]))
        {
            grp->l2tap = 1;
            continue;
        }
#if defined( QETH_TUN_PROXY )
        else if(!strcasecmp("proxy",argv[i]) && (i+1) < argc)
        {
            free( grp->ttproxy );
            grp->ttproxy = strdup(argv[++i]);
            continue;
        }
#endif
        else
        {
            // HHC00918 "%1d:%04X %s: option %s unknown or specified incorrectly"
            WRMSG(HHC00918, "E", LCSS_DEVNUM, dev->typname, argv[i] );
        }
    }

    if (grouped)
    {
        /* Validate the arguments now that the group is complete. */

        DEVBLK  *cua;
        U16      destlink;
        int      i, work_rc, pfxlen, chpid;
        MAC      mac;
        HRB      hrb;
        char     c;
        char    *p;
        static const BYTE zeromac[IFHWADDRLEN] = {0};

#if defined( OPTION_W32_CTCI )
        /* The 'ipaddr' and 'netmask' are REQUIRED parameters */
        if (!grp->ttipaddr)
        {
            // "%1d:%04X %s: Required parameter '%s' missing"
            WRMSG( HHC00917, "E", LCSS_DEVNUM, dev->typname, "ipaddr" );
            retcode = -1;
        }
        if (!grp->ttnetmask && !grp->ttpfxlen)
        {
            // "%1d:%04X %s: Required parameter '%s' missing"
            WRMSG( HHC00917, "E", LCSS_DEVNUM, dev->typname, "netmask" );
            retcode = -1;
        }
#endif

        /* If no tuntap device was specified use the defined default */
        if (!grp->ttdev)
            grp->ttdev = strdup( DEF_NETDEV );

        /* Check the grp->tthwaddr value */
        if (grp->tthwaddr)
        {
            if (ParseMAC( grp->tthwaddr, mac ) != 0 ||
                memcmp( mac, zeromac, IFHWADDRLEN ) == 0)
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "hwaddr", grp->tthwaddr );
                retcode = -1;
                free(grp->tthwaddr);
                grp->tthwaddr = NULL;
            }
        }

        /* Check the grp->ttipaddr and grp->ttpfxlen values */
        if (grp->ttipaddr)
        {
            // Check whether a numeric IPv4 address has been specified.
            memset( &hrb, 0, sizeof(hrb) );
            hrb.wantafam = AF_INET;
            hrb.numeric = TRUE;
            memcpy( hrb.host, grp->ttipaddr, strlen(grp->ttipaddr) );
            work_rc = resolve_host( &hrb);
            if (work_rc == 0)
            {
                hinet_pton( AF_INET, grp->ttipaddr, grp->confipaddr4 );
            }
            else
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "ipaddr", grp->ttipaddr );
                retcode = -1;
                free(grp->ttipaddr);
                grp->ttipaddr = NULL;
                if(grp->ttpfxlen)
                {
                    free(grp->ttpfxlen);
                    grp->ttpfxlen = NULL;
                }
                if(grp->ttnetmask)
                {
                    free(grp->ttnetmask);
                    grp->ttnetmask = NULL;
                }
            }
        }

        // Validate both netmask and prefix-length...

        /* Optional default gateway for off-subnet traffic (l2tap mode) */
        if (grp->ttgateway)
        {
            memset( &hrb, 0, sizeof(hrb) );
            hrb.wantafam = AF_INET;
            hrb.numeric  = TRUE;
            memcpy( hrb.host, grp->ttgateway, strlen(grp->ttgateway) );
            work_rc = resolve_host( &hrb );
            if (work_rc == 0)
            {
                (void) hinet_pton( AF_INET, grp->ttgateway, grp->confgateway4 );
            }
            else
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "gateway", grp->ttgateway );
                retcode = -1;
                free( grp->ttgateway );
                grp->ttgateway = NULL;
            }
        }

        /* The opt-in TAP transport requires a real Ethernet TAP device,
           which the Windows (CTCI) and macOS (utun) builds cannot
           provide; reject the option here rather than failing at open
           time. */
#if defined( OPTION_W32_CTCI ) || defined( __APPLE__ )
        if (grp->l2tap)
        {
            // HHC00919 "%1d:%04X %s: Option %s is not supported on this platform"
            WRMSG( HHC00919, "E", LCSS_DEVNUM, dev->typname, "tap" );
            retcode = -1;
        }
#endif

        /* 'gateway' is only meaningful for the TAP transport. */
        if (grp->ttgateway && !grp->l2tap)
        {
            // HHC00918 "%1d:%04X %s: Option %s unknown or specified incorrectly"
            WRMSG( HHC00918, "W", LCSS_DEVNUM, dev->typname, "gateway" );
            free( grp->ttgateway );
            grp->ttgateway = NULL;
        }

#if defined( QETH_TUN_PROXY )
        /* 'proxy' names an existing host LAN interface, and only makes */
        /* sense in Layer 3 mode: with tap the guest is on the LAN       */
        /* (bridge) itself and answers ARP and NDP for itself.           */
        if (grp->ttproxy)
        {
            if (grp->l2tap)
            {
                // HHC00918 "%1d:%04X %s: Option %s unknown or specified incorrectly"
                WRMSG( HHC00918, "W", LCSS_DEVNUM, dev->typname, "proxy" );
                free( grp->ttproxy );
                grp->ttproxy = NULL;
            }
            else if (strlen( grp->ttproxy ) >= IFNAMSIZ
                     || !if_nametoindex( grp->ttproxy ))
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG( HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "proxy", grp->ttproxy );
                retcode = -1;
                free( grp->ttproxy );
                grp->ttproxy = NULL;
            }
#if defined( ENABLE_IPV6 )
            else if (grp->ttipaddr6)
            {
#if defined( HAVE_NET_IF_UTUN_H )
                /* With a prefix (e.g. /64) the guest's IPv6 addresses  */
                /* are in a routed prefix of their own and need no      */
                /* publishing. Without one, the guest is presumably in  */
                /* the LAN's prefix, which macOS cannot proxy.          */
                if (!grp->ttpfxlen6 || atoi( grp->ttpfxlen6 ) == 128)
                {
                    // HHC05113 "%1d:%04X %s: Option proxy: macOS cannot publish the guest's IPv6 addresses on %s; IPv4 only"
                    WRMSG( HHC05113, "W", LCSS_DEVNUM, dev->typname, grp->ttproxy );
                }
#else
                /* Linux answers for published IPv6 addresses only   */
                /* with proxy_ndp set on the interface.              */
                char  path[ 128 ];
                FILE* f;
                int   on = -1;

                MSGBUF( path, "/proc/sys/net/ipv6/conf/%s/proxy_ndp", grp->ttproxy );
                if ((f = fopen( path, "r" )))
                {
                    if (fscanf( f, "%d", &on ) != 1)
                        on = -1;
                    fclose( f );
                }
                if (on == 0)
                {
                    // HHC05114 "%1d:%04X %s: Option proxy: net.ipv6.conf.%s.proxy_ndp is 0; the guest's IPv6 addresses are not answered for until it is 1"
                    WRMSG( HHC05114, "W", LCSS_DEVNUM, dev->typname, grp->ttproxy );
                }
#endif
            }
#endif // defined( ENABLE_IPV6 )
        }
#endif // defined( QETH_TUN_PROXY )

        if (1
            && !grp->ttnetmask
            && !grp->ttpfxlen
        )
        {
            // Neither was specified...

            grp->ttnetmask = strdup("255.255.255.255");
            grp->ttpfxlen  = strdup("32");
        }
        else if (1
            && grp->ttnetmask
            && grp->ttpfxlen
        )
        {
            // BOTH were specified...

            char *ttpfxlen  = NULL;
            char *ttnetmask = NULL;

            VERIFY( netmask2prefix( grp->ttnetmask, &ttpfxlen  ) == 0 );
            VERIFY (prefix2netmask( grp->ttpfxlen,  &ttnetmask ) == 0 );

            if (0
                || str_caseless_ne( ttnetmask, grp->ttnetmask )
                || str_caseless_ne( ttpfxlen,  grp->ttpfxlen )
            )
            {
                // "%1d:%04X %s: %s \"%s\" inconsistent with %s \"%s\""
                WRMSG( HHC03998, "E", LCSS_DEVNUM, dev->typname
                    ,"prefix length", grp->ttpfxlen
                    ,"netmask",       grp->ttnetmask
                );

                retcode = -1;

                free( grp->ttnetmask );
                free( grp->ttipaddr  );
                free( grp->ttpfxlen  );

                grp->ttnetmask = NULL;
                grp->ttipaddr  = NULL;
                grp->ttpfxlen  = NULL;
            }
        }
        else if (grp->ttnetmask)
        {
            /* Build prefix length based on netmask... */

            char *ttpfxlen = NULL;

            if (netmask2prefix( grp->ttnetmask, &ttpfxlen ) == 0)
            {
                free( grp->ttpfxlen );
                grp->ttpfxlen = ttpfxlen; // (already strdup'ed)
            }
            else
            {
                // "%1d:%04X %s: option %s value %s invalid"
                WRMSG( HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "netmask", grp->ttnetmask );
                retcode = -1;

                free( grp->ttnetmask );
                free( grp->ttipaddr  );
                free( grp->ttpfxlen  );

                grp->ttnetmask = NULL;
                grp->ttipaddr  = NULL;
                grp->ttpfxlen  = NULL;
            }
        }
        else
        {
            /* Build netmask based on prefix length... */

            char *ttnetmask = NULL;

            if (prefix2netmask( grp->ttpfxlen, &ttnetmask ) == 0)
            {
                free( grp->ttnetmask );
                grp->ttnetmask = ttnetmask; // (already strdup'ed)
            }
            else
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "ipaddr", grp->ttipaddr );
                retcode = -1;

                free( grp->ttpfxlen  );
                free( grp->ttipaddr  );
                free( grp->ttnetmask );

                grp->ttpfxlen  = NULL;
                grp->ttipaddr  = NULL;
                grp->ttnetmask = NULL;
            }
        }

#if defined( ENABLE_IPV6 )
        /* Check the grp->ttipaddr6 and grp->ttpfxlen6 values */
        if (grp->ttipaddr6)
        {
            // Check whether a numeric IPv6 address has been specified.
            memset( &hrb, 0, sizeof(hrb) );
            hrb.wantafam = AF_INET6;
            hrb.numeric = TRUE;
            memcpy( hrb.host, grp->ttipaddr6, strlen(grp->ttipaddr6) );
            work_rc = resolve_host( &hrb);
            if (work_rc == 0)
            {
                hinet_pton( AF_INET6, grp->ttipaddr6, grp->confipaddr6 );
            }
            else
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "ipaddr6", grp->ttipaddr6 );
                retcode = -1;
                free( grp->ttipaddr6 );
                free( grp->ttpfxlen6 );
                grp->ttipaddr6 = NULL;
                grp->ttpfxlen6 = NULL;
            }
        }
        if (grp->ttpfxlen6)
        {
            // Check whether a numeric prefix in the range 1 to 128 has been specified.
            work_rc = 0;
            for (p = grp->ttpfxlen6; isdigit((unsigned char)*p); p++) { }
            if (*p != '\0' || !strlen(grp->ttpfxlen6))
                work_rc = -1;
            pfxlen = atoi(grp->ttpfxlen6);
            if (work_rc != 0 || pfxlen > 128 )
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "ipaddr6", grp->ttpfxlen6 );
                retcode = -1;
                free( grp->ttpfxlen6 );
                free( grp->ttipaddr6 );
                grp->ttpfxlen6 = NULL;
                grp->ttipaddr6 = NULL;
            }
        }
#endif /* defined( ENABLE_IPV6 ) */

        /* Check the MTU value */
        if (grp->ttmtu)
        {
            U16 uMTU = (U16) atoi( grp->ttmtu );
            if (uMTU < QETH_MIN_MTU)
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG( HHC00916, "E", LCSS_DEVNUM,
                    dev->typname, "mtu", grp->ttmtu );
                retcode = -1;
                free( grp->ttmtu );
                grp->ttmtu = NULL;
            }
        }

        /* Check the grp->ttchpid value */
        if (grp->ttchpid)
        {
            if(sscanf(grp->ttchpid, "%x%c", &chpid, &c) != 1 || chpid < 0x00 || chpid > 0xFF)
            {
                // HHC00916 "%1d:%04X %s: option %s value %s invalid"
                WRMSG(HHC00916, "E", LCSS_DEVNUM, dev->typname,
                                     "chpid", grp->ttchpid );
                retcode = -1;
                free(grp->ttchpid);
                grp->ttchpid = NULL;
            }
            else
            {
                for (i = 0; i < dev->group->members; i++)
                {
                    dev->group->memdev[i]->pmcw.chpid[0] = chpid;
                }
            }
        }

        /* Initialize each device's Full Link Address array */
        cua = dev->group->memdev[0];
        destlink = 0x000D; // ZZ FIXME: where should this come from?
        for(i = 0; i < dev->group->members; i++) {
            dev->group->memdev[i]->fla[0] =
                (destlink << 8) | (cua->devnum & 0x00FF);
        }

        /* Initialize mask fields */
        if(grp->ttpfxlen) {
            mask4 = makepfxmask4( grp->ttpfxlen );
            STORE_FW( grp->confpfxmask4, mask4 );
        }
        if(grp->ttpfxlen6)
            makepfxmask6( grp->ttpfxlen6, grp->confpfxmask6 );

#if defined( HERC_TUN_ROUTE6 )
        /* A network another interface already has can't be routed here */
        if (retcode == 0)
            tun_check_prefix6( dev, grp );
#endif
    }

    return retcode;

} /* end function qeth_init_handler */


/*-------------------------------------------------------------------*/
/* Query the device definition                                       */
/*-------------------------------------------------------------------*/
static void qeth_query_device (DEVBLK *dev, char **devclass,
                               int buflen, char *buffer)
{
char filename[ PATH_MAX + 1 ];          /* full path or just name    */

char qdiostat[80] = {0};
char incomplete[16] = {0};
char status[sizeof(qdiostat)] = {0};
char active[8] = {0};
OSA_GRP *grp;

    BEGIN_DEVICE_CLASS_QUERY( "OSA", dev, devclass, buflen, buffer );

    grp = (OSA_GRP*) dev->group->grp_data;

    if (dev->group->acount == dev->group->members)
    {
        char ttifname[IFNAMSIZ+2];
        char dropped[17] = {0}; // " dr[%u]"

        STRLCPY( ttifname, grp->ttifname );
        if (ttifname[0])
            STRLCAT( ttifname, " " );

        if (grp->debugmask & DBGQETHDROP)
            MSGBUF( dropped, " dr[%u]", dev->qdio.dropcnt );

        MSGBUF( qdiostat, "%stx[%u] rx[%u]%s "
            , ttifname
            , dev->qdio.txcnt
            , dev->qdio.rxcnt
            , dropped
        );
    }

    if (dev->group->acount != dev->group->members)
        STRLCPY( incomplete, "*Incomplete " );

    if (dev->scsw.flag2 & SCSW2_Q)
        STRLCPY( status, qdiostat );

    if (dev->qdio.idxstate == MPC_IDX_STATE_ACTIVE)
        STRLCPY( active, "IDX " );

    snprintf( buffer, buflen, "QDIO %s%s%s%sIO[%"PRIu64"]"
        , incomplete
        , status
        , active
        , grp ? (grp->debugmask ? "debug " : "") : ""
        , dev->excps
    );

} /* end function qeth_query_device */


/*-------------------------------------------------------------------*/
/* Close the device                                                  */
/*-------------------------------------------------------------------*/
static int qeth_close_device ( DEVBLK *dev )
{
DEVGRP *group = (DEVGRP*)dev->group;
OSA_GRP *grp = (OSA_GRP*)(group ? group->grp_data : NULL);

    if (!dev->member && dev->group && dev->group->grp_data)
    {
        int i, ttfd = grp->ttfd;

        PTT_QETH_TRACE( "b4 clos halt", 0,0,0 );
        for (i=0; i < dev->group->members; i++)
        {
            if (QTYPE_READ == group->memdev[i]->qtype)
                qeth_halt_read_device( group->memdev[i], grp );
            else if (QTYPE_DATA == group->memdev[i]->qtype)
                qeth_halt_data_device( group->memdev[i], grp );
        }
        USLEEP( OSA_TIMEOUTUS ); /* give it time to exit */
        PTT_QETH_TRACE( "af clos halt", 0,0,0 );

        PTT_QETH_TRACE( "b4 clos ttfd", 0,0,0 );
        grp->ttfd = -1;
        dev->fd = -1;
        if(ttfd > 0)
            TUNTAP_Close(ttfd, grp->internal);
        PTT_QETH_TRACE( "af clos ttfd", 0,0,0 );

        PTT_QETH_TRACE( "b4 clos pipe", 0,0,0 );
        for (i=0; i < group->members; i++)
        {
            if(grp->dds[i].ppfd[0])
                close_pipe(grp->dds[i].ppfd[0]);
            if(grp->dds[i].ppfd[1])
                close_pipe(grp->dds[i].ppfd[1]);
        }
        PTT_QETH_TRACE( "af clos pipe", 0,0,0 );

        PTT_QETH_TRACE( "b4 clos othr", 0,0,0 );

        free( grp->ttdev    );
        free( grp->tthwaddr  );
        free( grp->ttipaddr  );
        free( grp->ttpfxlen  );
        free( grp->ttnetmask );
        free( grp->ttipaddr6 );
        free( grp->ttpfxlen6 );
        free( grp->ttmtu     );
        free( grp->ttchpid   );
        free( grp->ttgateway );
#if defined( QETH_TUN_PROXY )
        hdl_delshut( tun_proxy_term, grp );
#endif
        free( grp->ttproxy   );

        if (grp->l2tap)
        {
            int i;
            for (i = 0; i < QETH_ARP_PEND_MAX; i++)
            {
                free( grp->arppend[i].ip );
                grp->arppend[i].ip    = NULL;
                grp->arppend[i].len   = 0;
                grp->arppend[i].tries = 0;
            }
        }

        PTT_QETH_TRACE( "af clos othr", 0,0,0 );

        PTT_QETH_TRACE( "b4 clos fbuf", 0,0,0 );
        remove_and_free_any_buffers_on_chain( &grp->idx );
        for (i=0; i < group->members; i++)
            remove_and_free_any_buffers_on_chain( &grp->dds[i].l3r );
        PTT_QETH_TRACE( "af clos fbuf", 0,0,0 );

        destroy_condition( &grp->q_idxrt_cond );
        destroy_condition( &grp->q_hread_cond );
        destroy_condition( &grp->q_hdata_cond );

        destroy_lock( &grp->qlock );
        destroy_lock( &grp->idx.lockbhr );
        for (i=0; i < group->members; i++)
            destroy_lock( &grp->dds[i].l3r.lockbhr );

        PTT_QETH_TRACE( "b4 clos fgrp", 0,0,0 );
        free( group->grp_data );
        group->grp_data = NULL;
        PTT_QETH_TRACE( "af clos fgrp", 0,0,0 );
    }
    else
        dev->fd = -1;

    return 0;
} /* end function qeth_close_device */


#if defined( _FEATURE_QDIO_THININT )
/*-------------------------------------------------------------------*/
/* QDIO Set Subchannel Indicator                                     */
/*-------------------------------------------------------------------*/
static int qeth_set_sci ( DEVBLK *dev, void *desc )
{
CHSC_REQ21 *req21 = (void *)desc;
RADR alsi, dsci;
BYTE ks, kc;
U16 opc;

    FETCH_HW(opc,req21->opcode);

    if(opc)
        return 3; // Invalid operation code

    FETCH_DW(alsi, req21->alsi);
    ks = req21->sk & CHSC_REQ21_KS;

    FETCH_DW(dsci, req21->dsci);
    kc = (req21->sk & CHSC_REQ21_KC) << 4;

    if(alsi && dsci)
    {
        if(STORCHK(alsi,0,ks,STORKEY_CHANGE,dev)
          || STORCHK(dsci,0,kc,STORKEY_CHANGE,dev))
        {
            dev->qdio.thinint = 0;
            return 3;
        }
        else
            dev->qdio.thinint = 1;

    }
    else
        dev->qdio.thinint = 0;

    dev->qdio.alsi = alsi;
    dev->qdio.ks   = ks;

    dev->qdio.dsci = dsci;
    dev->qdio.kc   = kc;

    return 0;
}
#endif /* defined( _FEATURE_QDIO_THININT ) */


/*-------------------------------------------------------------------*/
/* QDIO subsys desc                                                  */
/*-------------------------------------------------------------------*/
static int qeth_ssqd_desc ( DEVBLK *dev, void *desc )
{
    CHSC_RSP24 *rsp24 = (void *)desc;

    STORE_HW(rsp24->sch, dev->subchan);

    if(dev->pmcw.flag4 & PMCW4_Q)
    {
        rsp24->flags |= ( CHSC_FLAG_QDIO_CAPABILITY | CHSC_FLAG_VALIDITY );

        rsp24->qdioac1 |= ( AC1_SIGA_INPUT_NEEDED | AC1_SIGA_OUTPUT_NEEDED );
        rsp24->qdioac1 |= AC1_AUTOMATIC_SYNC_ON_OUT_PCI;

#if defined( _FEATURE_QEBSM )
        if (FACILITY_ENABLED_DEV( HERC_QEBSM ))
        {
            STORE_DW(rsp24->sch_token, IOID2TKN((dev->ssid << 16) | dev->subchan));
            rsp24->qdioac1 |= ( AC1_SC_QEBSM_AVAILABLE | AC1_SC_QEBSM_ENABLED );
        }
#endif

#if defined( _FEATURE_QDIO_THININT )
        if (FACILITY_ENABLED_DEV( HERC_QDIO_THININT ))
            rsp24->qdioac1 |= AC1_AUTOMATIC_SYNC_ON_THININT;
#endif

        rsp24->icnt = QETH_QDIO_READQ;
        rsp24->ocnt = QETH_QDIO_WRITEQ;

        rsp24->qdioac1 |= AC1_UNKNOWN80;
        STORE_HW(rsp24->qdioac2, QETH_AC2_UNKNOWN4000+QETH_AC2_UNKNOWN2000);
    }

    return 0;
}


/*-------------------------------------------------------------------*/
/* Execute a Channel Command Word                                    */
/*-------------------------------------------------------------------*/
static void qeth_execute_ccw ( DEVBLK *dev, BYTE code, BYTE flags,
        BYTE chained, U32 count, BYTE prevcode, int ccwseq,
        BYTE *iobuf, BYTE *more, BYTE *unitstat, U32 *residual )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
U32 num;                                /* Number of bytes to move   */

    UNREFERENCED(flags);
    UNREFERENCED(ccwseq);

    /* Clear the output */
    *more = 0;
    *unitstat = 0;
    *residual = 0;

    /* Command reject if the device group has not been established */
    if((dev->group->acount != dev->group->members)
      && !(IS_CCW_SENSE(code) || IS_CCW_NOP(code) || (code == OSA_RCD)))
    {
        /* Set Intervention required sense, and unit check status */
        dev->sense[0] = SENSE_IR;
        *unitstat = CSW_CE | CSW_DE | CSW_UC;
        return;
    }

    /* Display various information, maybe */
    if (grp->debugmask & DBGQETHCCW)
    {
        // "%1d:%04X %s: Code %02X: Flags %02X: Count %08X: Chained %02X: PrevCode %02X: CCWseq %d"
        WRMSG( HHC03992, "D", LCSS_DEVNUM,
            dev->typname, code, flags, count, chained, prevcode, ccwseq );
    }

    /* Process depending on CCW opcode */
    switch (code) {

    case 0x01:
    /*---------------------------------------------------------------*/
    /* WRITE                                                         */
    /*---------------------------------------------------------------*/
    {
    int      datalen, length;
    U32      first4;
    char     contentstring[256] = {0};

        /* Prepare the contentstring. */
        dev->dev_data = &contentstring;

        /* Get the first 4-bytes of the data. */
        FETCH_FW( first4, iobuf );
        length = datalen = count;

        /* Process the request */
        if (first4 == MPC_TH_FIRST4)
        {
            /* Process the request MPC_TH etc. */
            osa_adapter_cmd(dev,(MPC_TH*)iobuf,datalen);
        }
        else if (first4 == MPC_IEA_FIRST4)
        {
            /* Process the IEA. */
            osa_device_cmd(dev,(MPC_IEA*)iobuf,datalen);
        }
        else if (first4 == MPC_END_FIRST4)
        {
            /* Only ever seen during z/OS shutdown */
            if (grp->debugmask)
            {
                PTT_QETH_TRACE( "shut notify", dev->devnum,0,0 );
                mpc_display_description( dev, "Shutdown Notify" );
                MPC_DUMP_DATA( "END", iobuf, datalen, FROM_GUEST );
            }
        }
        else
        {
            /* Display the unrecognised data. */
            mpc_display_description( dev, "Unrecognised Request" );
            if (length >= 256)
                length = 256;
            MPC_DUMP_DATA( "???", iobuf, length, FROM_GUEST );
        }

        /* Return normal status */
        *unitstat = CSW_CE | CSW_DE;
        *residual = 0;
        *more = 0;

        /* Finished with the contentstring. */
        dev->dev_data = NULL;

        break;
    }


    case 0x02:
    /*---------------------------------------------------------------*/
    /* READ                                                          */
    /*---------------------------------------------------------------*/
    {
    OSA_BHR *bhr;
    BYTE    *iodata;
    U32      datalen, length;
    U32      first4;
        /*
        ** Our purpose is to satisfy the program's request to read
        ** an IDX response. If there is a response queued (chained)
        ** then we return our response thereby satisfying the read,
        ** and exit with normal CSW status.
        **
        ** If we don't have an IDX response queued/chained though,
        ** then how we react depends on whether IDX handshaking is
        ** still active or not.
        **
        ** If IDX is not active (i.e. our dev->qdio.idxstate field
        ** is not MPC_IDX_STATE_ACTIVE) we return with a CSW status
        ** of unit check with status modifier (i.e. the read failed
        ** because there were no response buffers queued/chained to
        ** satisfy their read request with).
        **
        ** Otherwise as long as IDX is still active, we simply wait
        ** until a response is eventually queued (chained) so we can
        ** then use it to satisfy their read request with. That is
        ** to say, we will wait forever for a response to be queued
        ** as long as IDX is still active (we only exit when there
        ** is a response to give them or IDX is no longer active).
        */
        PTT_QETH_TRACE( "read entr", 0,0,0 );

        while (dev->qdio.idxstate == MPC_IDX_STATE_ACTIVE)
        {
            /* Remove IDX response buffer from chain. */
            PTT_QETH_TRACE( "b4 rd rmbuf", 0,0,0 );
            bhr = remove_buffer_from_chain( &grp->idx );
            PTT_QETH_TRACE( "af rd rmbuf", bhr,0,0 );

            if (bhr)
            {
                /* Point to response data and get its length. */
                iodata = (BYTE*)bhr + SizeBHR;
                length = datalen = bhr->datalen;

                /* Set the residual length and normal status. */
                if (count >= datalen)
                {
                    *more     = 0;
                    *residual = count - datalen;
                }
                else
                {
                    datalen   = count;
                    *more     = 1;
                    *residual = 0;
                }
                *unitstat = CSW_CE | CSW_DE;

                /* What type of IDX response is this? */
                FETCH_FW( first4, iodata );

                if (first4 == MPC_TH_FIRST4)
                {
                    MPC_TH *th = (MPC_TH*)iodata;

                    /* Set the transmission header sequence number. */
                    STORE_FW( th->seqnum, ++grp->seqnumth );

                    /* Display the response MPC_TH etc., maybe. */
                    DBGUPD( dev, 1, iodata, 0, TO_GUEST, "%s: Response", bhr->content );
                }
                else if (first4 == MPC_IEA_FIRST4)
                {
                    /* Display the response MPC_IEAR, maybe. */
                    DBGUPD( dev, 3, iodata, datalen, TO_GUEST, "%s: Response", bhr->content );
                }
                else if (first4 == MPC_END_FIRST4)
                {
                    /* Only ever seen during z/OS shutdown */
                    if (grp->debugmask)
                    {
                        PTT_QETH_TRACE( "shut ack", 0,0,0 );
                        mpc_display_description( dev, "Shutdown Acknowledge" );
                        MPC_DUMP_DATA( "END", iobuf, length, TO_GUEST );
                    }
                }
                else
                {
                    /* Display the unrecognised data. */
                    mpc_display_description( dev, "Unrecognised Response" );
                    if (length >= 256)
                        length = 256;
                    MPC_DUMP_DATA( "???", iodata, length, TO_GUEST );
                }

                /* Copy IDX response data to i/o buffer. */
                memcpy( iobuf, iodata, datalen );

                /* Free IDX response buffer. Read is complete. */
                free( bhr->content );
                free( bhr );
                break; /*while*/
            }

            /* There are no IDX response buffers chained. */
            if(dev->qdio.idxstate != MPC_IDX_STATE_ACTIVE)
            {
                /* Return unit check with status modifier. */
                dev->sense[0] = 0;
                *unitstat = CSW_CE | CSW_DE | CSW_UC | CSW_SM;
                break; /*while*/
            }

            /* Wait for an IDX response buffer to be chained. */
            obtain_lock( &grp->qlock );
            {
                PTT_QETH_TRACE( "read wait", 0,0,0 );
                wait_condition( &grp->q_idxrt_cond, &grp->qlock );
            }
            release_lock( &grp->qlock );

        } /* end while (dev->qdio.idxstate == MPC_IDX_STATE_ACTIVE) */

        if (dev->qdio.idxstate == MPC_IDX_STATE_HALTING)
        {
            obtain_lock( &grp->qlock );
            {
                PTT_QETH_TRACE( "read hlt ack", 0,0,0 );
                dev->qdio.idxstate = MPC_IDX_STATE_INACTIVE;
                signal_condition( &grp->q_hread_cond );
            }
            release_lock( &grp->qlock );
        }

        PTT_QETH_TRACE( "read exit", 0,0,0 );

        break; /*switch*/

    } /* end case 0x02: READ */


    case 0x03:
    /*---------------------------------------------------------------*/
    /* CONTROL NO-OPERATION                                          */
    /*---------------------------------------------------------------*/

        *residual = 0;
        *unitstat = CSW_CE | CSW_DE;
        break;


    case 0x14:
    /*---------------------------------------------------------------*/
    /* SENSE COMMAND BYTE                                            */
    /*---------------------------------------------------------------*/
    {
        /* We currently do not support emulated 3088 CTCA mode */
        dev->sense[0] = SENSE_CR;
        *unitstat = CSW_CE | CSW_DE | CSW_UC;
        break;
    }

    case 0x04:
    /*---------------------------------------------------------------*/
    /* SENSE                                                         */
    /*---------------------------------------------------------------*/

        /* Calculate residual byte count */
        num = (count < dev->numsense) ? count : dev->numsense;
        *residual = count - num;
//???   if (count < dev->numsense) *more = 1;

        /* Copy device sense bytes to channel I/O buffer */
        memcpy (iobuf, dev->sense, num);

        /* Clear the device sense bytes */
        memset (dev->sense, 0, sizeof(dev->sense));

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;
        break;


    case 0xE4:
    /*---------------------------------------------------------------*/
    /* SENSE ID                                                      */
    /*---------------------------------------------------------------*/

        /* Calculate residual byte count */
        num = (count < dev->numdevid) ? count : dev->numdevid;
        *residual = count - num;
//???   if (count < dev->numdevid) *more = 1;

        /* Copy device identifier bytes to channel I/O buffer */
        memcpy (iobuf, dev->devid, num);

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;

        /* Display formatted Sense Id information, maybe */
        if (grp->debugmask & DBGQETHUPDOWN)
        {
            char buf[1024];
            // HHC03995 "%1d:%04X %s: %s:\n%s"
            WRMSG(HHC03995, "D", LCSS_DEVNUM,
                dev->typname, "SID", FormatSID( iobuf, num, buf, sizeof( buf )));
//          MPC_DUMP_DATA( "SID", iobuf, num, ' ' );
        }
        break;


    case OSA_RCD:
    /*---------------------------------------------------------------*/
    /* READ CONFIGURATION DATA                                       */
    /*---------------------------------------------------------------*/
    {
        /* Build the configuration data area */
        U32 len = dev->rcd (dev, iobuf, count);

        /* Calculate residual byte count */
        num = (count < len ? count : len);
        *residual = count - num;
        if (count < len) *more = 1;

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;

        /* Display formatted Read Configuration Data records, maybe */
        if (grp->debugmask & DBGQETHUPDOWN)
        {
            char buf[1024];
            // HHC03995 "%1d:%04X %s: %s:\n%s"
            WRMSG(HHC03995, "D", LCSS_DEVNUM,
                dev->typname, "RCD", FormatRCD( iobuf, num, buf, sizeof( buf )));
//          MPC_DUMP_DATA( "RCD", iobuf, num, ' ' );
        }
        break;
    }


    case OSA_SII:
    /*---------------------------------------------------------------*/
    /* SET INTERFACE IDENTIFIER                                      */
    /*---------------------------------------------------------------*/
    {
        // ZZ FIXME: PROGRAMMING NOTE: z/VM appears to always reject
        // this command so for the time being so will we. Since we're
        // not 100% sure about this however (we may later determine
        // that we actually need it), we shall simply disable it via
        // temporary #if statements. Once we know for certain we can
        // then remove the #ifs and keep the only code we need.

#if 0   // ZZ FIXME: should we be doing this?

        /* z/VM 5.3 always rejects this command so we will too */
        dev->sense[0] = SENSE_CR;
        *unitstat = CSW_CE | CSW_DE | CSW_UC;
        break;

#else   // ZZ FIXME: or should we be doing this instead?

        U32 iir;                    /* Work area to validate IIR     */
        FETCH_FW(iir,iobuf);        /* Fetch IIR into work area      */

        /* Command Reject if the Interface ID Record is invalid.
           Note: we only support one interface with an ID of 0. */
        if ((iir & 0xFFFCFFFF) != 0xB0000000 ||
            (iir & 0x00030000) == 0x00030000)
        {
            dev->sense[0] = SENSE_CR;
            *unitstat = CSW_CE | CSW_DE | CSW_UC;
            break;
        }

        /* Save the requested Interface ID for later unless it's
           not chained (to a presumably following RNI command) */
        if (chained)
            grp->iir = iir;

        /* Calculate residual byte count */
        num = (count < SII_SIZE) ? count : SII_SIZE;
        *residual = count - num;
        if (count < SII_SIZE) *more = 1;

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;

        /* Display various information, maybe */
        if (grp->debugmask & DBGQETHUPDOWN) {
            MPC_DUMP_DATA( "SII", iobuf, num, ' ' );
        }

        break;

#endif // ZZ FIXME
    }


    case OSA_RNI:
    /*---------------------------------------------------------------*/
    /* READ NODE IDENTIFIER                                          */
    /*---------------------------------------------------------------*/
    {
        U32 len = sizeof(node_data);
        ND *nd = (ND*)iobuf;            /* Node Descriptor pointer   */
        DEVBLK *cua;                    /* Our Control Unit device   */

        /* Command Reject if not chained from Set Interface ID */
        if (!chained || prevcode != OSA_SII)
        {
            dev->sense[0] = SENSE_CR;
            *unitstat = CSW_CE | CSW_DE | CSW_UC;
            break;
        }

        /* The first device in the group is the control unit */
        cua = dev->group->memdev[0];

        /* If the Node Selector was zero an ND and one or more
           NQs are returned. Otherwise just the ND is returned. */
        if ((grp->iir & 0x00030000) != 0)
            len = sizeof(ND);

        /* Copy configuration data from template */
        memcpy (iobuf, node_data, len);

        /* Insert the CHPID of the node into the Node Descriptor ND */
        nd->tag[0] = dev->pmcw.chpid[0];

        /* Update the Node Qualifier information if they want it */
        if (len > (int)sizeof(ND))
        {
            NQ *nq = (NQ*)nd + 1;       /* Point to Node Qualifier */

            /* Insert the CULA CHPID and device number into the NQ */
            nq->rsrvd[1] = cua->pmcw.chpid[0];
            nq->rsrvd[2] = cua->devnum & 0xFF;
        }

        /* Calculate residual byte count */
        num = (count < len ? count : len);
        *residual = count - num;
        if (count < len) *more = 1;

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;

        /* Display formatted Read Node Information, maybe */
        if (grp->debugmask & DBGQETHUPDOWN)
        {
            char buf[1024];
            // HHC03995 "%1d:%04X %s: %s:\n%s"
            WRMSG(HHC03995, "D", LCSS_DEVNUM,
                dev->typname, "RNI", FormatRNI( iobuf, num, buf, sizeof( buf )));
//          MPC_DUMP_DATA( "RNI", iobuf, num, ' ' );
        }
        break;
    }


    case OSA_EQ:
    /*---------------------------------------------------------------*/
    /* ESTABLISH QUEUES                                              */
    /*---------------------------------------------------------------*/
    {
        QDIO_QDR *qdr = (QDIO_QDR*)iobuf;
        QDIO_QDES0 *qdes;
        int qdr_len;
        int accerr = 0;
        int i;

        dev->qdio.i_qcnt = qdr->iqdcnt < QDIO_MAXQ ? qdr->iqdcnt : QDIO_MAXQ;
        dev->qdio.o_qcnt = qdr->oqdcnt < QDIO_MAXQ ? qdr->oqdcnt : QDIO_MAXQ;

        DBGTRC( dev, "Establish Queues: Entry");
        PTT_QETH_TRACE( "eq entry", dev->qdio.i_qcnt, dev->qdio.o_qcnt, 0 );

        /* Calculate length of Queue Descriptor Record */
        qdr_len = 0x40;                            /* From start to descriptors */
        qdr_len += (qdr->iqdcnt*(qdr->iqdsz<<2));  /* The input queue descriptors */
        qdr_len += (qdr->oqdcnt*(qdr->oqdsz<<2));  /* The output queue descriptors */

        /* Display Queue Descriptor Record, maybe */
        if (grp->debugmask) {
            net_data_trace( dev, (BYTE*)qdr, qdr_len, ' ', 'D', "QDR   ", 0 );
        }

        /* Check the Queue Information Block storage */
        FETCH_DW(dev->qdio.qiba,qdr->qiba);
        dev->qdio.qibk = qdr->qkey & 0xF0;

        if(!(accerr = STORCHK(dev->qdio.qiba,sizeof(QDIO_QIB)-1,dev->qdio.qibk,STORKEY_CHANGE,dev)))
        {
        QDIO_QIB *qib = (QDIO_QIB*)(dev->mainstor + dev->qdio.qiba);
            qib->ac |= QIB_AC_PCI; // Indicate PCI on output is supported
#if defined( _FEATURE_QEBSM )
            if (FACILITY_ENABLED_DEV( HERC_QEBSM ))
                qib->rflags |= QIB_RFLAGS_QEBSM;
#endif
        }

        /* Check input Queue Descriptor Entry storage */
        qdes = qdr->qdf0;

        for(i = 0; i < dev->qdio.i_qcnt; i++)
        {
            FETCH_DW( dev->qdio.i_sliba[i],  qdes->sliba );
            FETCH_DW( dev->qdio.i_sla[i],    qdes->sla   );
            FETCH_DW( dev->qdio.i_slsbla[i], qdes->slsba );

            dev->qdio.i_slibk[i]  = (qdes->keyp1)      & 0xF0;
            dev->qdio.i_slk[i]    = (qdes->keyp1 << 4) & 0xF0;
            dev->qdio.i_sbalk[i]  = (qdes->keyp2)      & 0xF0;
            dev->qdio.i_slsblk[i] = (qdes->keyp2 << 4) & 0xF0;

            accerr |= STORCHK( dev->qdio.i_slsbla[i], sizeof(QDIO_SLSB) - 1, dev->qdio.i_slsblk[i], STORKEY_CHANGE, dev );
            accerr |= STORCHK( dev->qdio.i_sla[i],    sizeof(QDIO_SL)   - 1, dev->qdio.i_slk[i],    STORKEY_REF,    dev );

            qdes = (QDIO_QDES0*) ((BYTE*)qdes+(qdr->iqdsz << 2));
        }

        /* Check output Queue Descriptor Entry storage */
        for(i = 0; i < dev->qdio.o_qcnt; i++)
        {
            FETCH_DW( dev->qdio.o_sliba[i],  qdes->sliba );
            FETCH_DW( dev->qdio.o_sla[i],    qdes->sla   );
            FETCH_DW( dev->qdio.o_slsbla[i], qdes->slsba );

            dev->qdio.o_slibk[i]  = (qdes->keyp1)      & 0xF0;
            dev->qdio.o_slk[i]    = (qdes->keyp1 << 4) & 0xF0;
            dev->qdio.o_sbalk[i]  = (qdes->keyp2)      & 0xF0;
            dev->qdio.o_slsblk[i] = (qdes->keyp2 << 4) & 0xF0;

            accerr |= STORCHK( dev->qdio.o_slsbla[i], sizeof(QDIO_SLSB) - 1, dev->qdio.o_slsblk[i], STORKEY_CHANGE, dev );
            accerr |= STORCHK( dev->qdio.o_sla[i],    sizeof(QDIO_SL)   - 1, dev->qdio.o_slk[i],    STORKEY_REF,    dev );

            qdes = (QDIO_QDES0*) ((BYTE*)qdes+(qdr->oqdsz << 2));
        }

        /* Initialize All Queues */
        qeth_init_queues(dev);

        /* Calculate residual byte count */
        num = (count < sizeof(QDIO_QDR)) ? count : sizeof(QDIO_QDR);
        *residual = count - num;
        if (count < sizeof(QDIO_QDR)) *more = 1;

        if(!accerr)
        {
            /* Return unit status */
            *unitstat = CSW_CE | CSW_DE;
            PTT_QETH_TRACE( "eq exit", *unitstat, 0, 0 );
        }
        else
        {
            /* Command reject on invalid or inaccessible storage addresses */
            dev->sense[0] = SENSE_CR;
            *unitstat = CSW_CE | CSW_DE | CSW_UC;
            PTT_QETH_TRACE( "*eq exit", *unitstat, dev->sense[0], accerr );
        }

        dp_trace( dev, "DP Establish Queues: member %d, %d input, %d output queue(s)%s",
            dev->member, dev->qdio.i_qcnt, dev->qdio.o_qcnt,
            accerr ? ", rejected" : "" );

        DBGTRC( dev, "Establish Queues: Exit");
        break;
    }


    case OSA_AQ:
    /*---------------------------------------------------------------*/
    /* ACTIVATE QUEUES                                               */
    /*---------------------------------------------------------------*/
    {
    fd_set readset;                         /* select read set       */
    struct timeval tv;                      /* select polling        */
    int fd;                                 /* select fd             */
    int rc=0;                               /* select rc (0=timeout) */
    OSA_PIME pime;                          /* thread pipe signal    */
    U32 qmask;
    int reader;                             /* we read the TUN       */

        /*
        ** PROGRAMMING NOTE: we use a relatively short timeout value
        ** for our select so that we can react fairly quickly to the
        ** guest readying (priming) additional output buffers in its
        ** existing Output Queue(s) because a SIGA-w is not required.
        */
        /* The first data device to get here reads the TUN; with   */
        /* several data devices it passes each packet on to the one */
        /* for its protocol (see dp_dispatch). When it stops, the   */
        /* next data device round its loop takes over.              */
        obtain_lock( &grp->qlock );
        {
            if (!grp->dpdev)
                grp->dpdev = dev;
        }
        release_lock( &grp->qlock );

        dev->scsw.flag2 |= SCSW2_Q;         /* Indicate QDIO active  */
        dev->qtype = QTYPE_DATA;            /* Identify ourselves    */

        dp_trace( dev, "DP Activate Queues: member %d, iqm=%8.8x oqm=%8.8x%s",
            dev->member, dev->qdio.i_qmask, dev->qdio.o_qmask,
            grp->dpdev == dev ? ", reads the TUN" : "" );

        DBGTRC( dev, "Activate Queues: Entry iqm=%8.8x oqm=%8.8x",dev->qdio.i_qmask, dev->qdio.o_qmask);
        PTT_QETH_TRACE( "actq entr", 0,0,0 );

        /* Initialize All Queues, again */
        qeth_init_queues(dev);

        /* Indicate ACTIVATE QUEUES is now active (looping) */
//      DBGTRC( dev, "Activate Queues: Becoming Active");
        dev->qdio.acqstate = ACQ_STATE_ACTIVE;

        /* Loop until halt signal is received via notification pipe */
        while (1)
        {
            /* Take over reading the TUN if no data device does */
            if (!grp->dpdev)
            {
                obtain_lock( &grp->qlock );
                {
                    if (!grp->dpdev)
                    {
                        grp->dpdev = dev;
                        dp_trace( dev, "DP Activate Queues: member %d now reads the TUN",
                            dev->member );
                    }
                }
                release_lock( &grp->qlock );
            }
            reader = (grp->dpdev == dev);

            /* Prepare to wait for pipe signal or additional packets */
            FD_ZERO( &readset );

            // PROGRAMMING NOTE: On Windows, the 'select' function can
            // only contain socket file descriptors as it was designed
            // solely for TCP/IP and not for regular file descriptors.
            // On Linux however, 'select' can contain any mixture of
            // regular file descriptors or socket file descriptors and
            // on Linux, the QETH interface file descriptor could be a
            // regular file file descriptor. Thus the special handling
            // for WIndows to prevent a "HHC90000D mixed set(s)" error.
#if defined( OPTION_W32_CTCI )
            fd = -1;
            if (socket_is_socket( DDS(dev)->ppfd[0] ))
            {
                FD_SET( DDS(dev)->ppfd[0], &readset );
                fd = DDS(dev)->ppfd[0];

                if (reader && socket_is_socket( grp->ttfd ))
                {
                    FD_SET( grp->ttfd, &readset );
                    fd = max( fd, grp->ttfd );
                }
            }
            else if (reader && socket_is_socket( grp->ttfd ))
            {
                FD_SET( grp->ttfd, &readset );
                fd = grp->ttfd;
            }
            /* Skip 'qeth_select' if neither file descriptor's valid */
            if (fd < 0)
            {
                USLEEP( OSA_TIMEOUTUS );
                continue;
            }
#else // Linux: always do 'qeth_select' on both file descriptors
            FD_SET( DDS(dev)->ppfd[0], &readset );
            fd = DDS(dev)->ppfd[0];

            /* Ensure TunTap descriptor is valid (i.e, created without error) */
            if ( reader && grp->ttfd >= 0 )
            {
                FD_SET( grp->ttfd, &readset );
                fd = max( fd, grp->ttfd );
            }
#endif // (Windows or Linux)

            /* Wait (but only very briefly) for more work to arrive */
            tv.tv_sec  = 0;
            tv.tv_usec = OSA_TIMEOUTUS;     /* Select timeout usecs  */
            rc = qeth_select( fd+1, &readset, &tv );
            /* Read pipe signal if one was sent */
            if (unlikely( rc && FD_ISSET( DDS(dev)->ppfd[0], &readset )))
            {
                memset(&pime, 0, sizeof(OSA_PIME));
                pime.length = (2 * sizeof(OSA_PIME));
                pime.signal = QDSIG_RESET;
                VERIFY( qeth_read_pipe( DDS(dev)->ppfd[0], &pime ) == pime.length);

                if (QDSIG_HALT == pime.signal || grp->debugmask & DBGQETHQUEUES)
                    DBGTRC( dev, "Activate Queues: %s received", qsig2str( pime.signal ));

                /* Exit immediately when requested to do so */
                if (QDSIG_HALT == pime.signal)
                    break;

                /* Process pipe signal */
                qmask = pime.data.qmask & (~(0xffffffff >> dev->qdio.i_qcnt));
                switch (pime.signal)
                {
                case QDSIG_READ:
                    DDS(dev)->rdpack = 0;
                    dev->qdio.i_qsiga |= qmask;
                    break;
                case QDSIG_RDMULT:
                    DDS(dev)->rdpack = 1;
                    dev->qdio.i_qsiga |= qmask;
                    break;
                case QDSIG_WRIT:
                    DDS(dev)->wrpack = 0;
                    dev->qdio.o_qsiga |= qmask;
                    break;
                case QDSIG_WRMULT:
                    DDS(dev)->wrpack = 1;
                    dev->qdio.o_qsiga |= qmask;
                    break;
                case QDSIG_WAKEUP:
                    break;
                default:
                    BREAK_INTO_DEBUGGER(); // (should not occur)
                }
            }

            /* Cannot process any input or output queues until the interface
               is (re-)enabled (which will very likely happen VERY soon!).
               This is MOSTLY (but not exclusively!) a Windows thing. */
            if (!grp->enabled)
            {
                USLEEP( OSA_TIMEOUTUS );
                continue;
            }

#if defined( QETH_IPV6_RA )
            /* Send an unsolicited IPv6 Router Advertisement when due */
            /* (with several data devices, the one that reads the TUN */
            /* sends it, on to the data device for IPv6)              */
            if (grp->l3 && !grp->l2tap && (reader || !QETH_MULTI_DP( dev )))
                qeth_ra_timer( dev, grp );
#endif

            /* With several data devices, pass the TUN's packets on to */
            /* the data device for their protocol, ourselves included  */
            if (DP_DISPATCH( dev, grp ) && reader && rc
                && grp->ttfd >= 0 && FD_ISSET( grp->ttfd, &readset ))
                dp_dispatch( dev, grp );

            /* Check if any new packets have arrived */
            if ((!DP_DISPATCH( dev, grp ) && rc && reader
                 && grp->ttfd >= 0 && FD_ISSET( grp->ttfd, &readset ))
                || DDS(dev)->l3r.firstbhr)
            {
                /* Process packets if Queue is available */
                if (likely( dev->qdio.i_qmask ))
                {
                    process_input_queues( dev );

                    /* Present "input available" interrupt if needed */
                    if (DDS(dev)->iqPCI)
                    {
                        PTT_QETH_TRACE( "actq iqPCI", 0,0,0 );
                        DDS(dev)->iqPCI = FALSE;
                        raise_adapter_interrupt( dev );
                    }
                }
                else if (DP_DISPATCH( dev, grp ))
                {
                    /* (no I/P queues? VERY unlikely!) */
                    remove_and_free_any_buffers_on_chain( &DDS(dev)->l3r );
                    dev->qdio.dropcnt++;
                }
                else /* (no I/P queues? VERY unlikely!) */
                {
                    if (QRC_SUCCESS == read_packet( dev, grp ))
                    {
                        dev->qdio.dropcnt++;
                        PTT_QETH_TRACE( "*actq drop", dev->qdio.i_qmask, 0, 0 );
                        if (grp->debugmask & DBGQETHDROP)
                        {
                            // "%1d:%04X %s: %s: Input dropped: %s"
                            WRMSG( HHC03810, "W", LCSS_DEVNUM,
                                dev->typname, grp->ttifname, "No available queues" );
                        }
                    }
                }
            }

            /* ALWAYS process all Output Queues each time regardless of
               whether the guest has recently executed a SIGA-w or not
               since most guests expect OSA devices to behave that way.
               (SIGA-w are NOT required to cause O/P queues processing,
               SIGA's simply say specific queue(s) should be processed.)
            */
            if (likely( dev->qdio.o_qmask ))
            {
                process_output_queues( dev );

                /* Present "output processed" interrupt if needed */
                if (DDS(dev)->oqPCI)
                {
                    PTT_QETH_TRACE( "actq oqPCI", 0,0,0 );
                    DDS(dev)->oqPCI = FALSE;
                    raise_adapter_interrupt( dev );
                }
            }
        }
        PTT_QETH_TRACE( "actq break", dev->devnum, 0,0 );

        /* Indicate ACTIVATE QUEUES is now INactive (NOT looping) */
        dev->qdio.acqstate = ACQ_STATE_INACTIVE;

        /* Give up the TUN */
        obtain_lock( &grp->qlock );
        {
            if (grp->dpdev == dev)
                grp->dpdev = NULL;
        }
        release_lock( &grp->qlock );
        dp_trace( dev, "DP Activate Queues: member %d, exit", dev->member );
//      DBGTRC( dev, "Activate Queues: Become Inactive");

        /* Acknowledge halt signal (how else could we reach here?) */
        if (pime.signal == QDSIG_HALT)
        {
            obtain_lock( &grp->qlock );
            {
                dev->scsw.flag2 &= ~SCSW2_Q;
                signal_condition( &grp->q_hdata_cond );
            }
            release_lock( &grp->qlock );
        }

        DBGTRC( dev, "Activate Queues: Exit");
        PTT_QETH_TRACE( "actq exit", 0,0,0 );

        /* Return unit status */
        *unitstat = CSW_CE | CSW_DE;
        break;
    }


    default:
    /*---------------------------------------------------------------*/
    /* INVALID OPERATION                                             */
    /*---------------------------------------------------------------*/
        DBGTRC(dev, "Unknown CCW opcode 0x%02X)",code);
        /* Set command reject sense byte, and unit check status */
        dev->sense[0] = SENSE_CR;
        *unitstat = CSW_CE | CSW_DE | CSW_UC;

    } /* end switch(code) */

    /* Display various information, maybe */
    if (grp->debugmask & DBGQETHCCW)
    {
        // "%1d:%04X %s: Status %02X: Residual %08X: More %02X"
        WRMSG( HHC03993, "D", LCSS_DEVNUM,
            dev->typname, *unitstat, *residual, *more );
    }

} /* end function qeth_execute_ccw */


/*-------------------------------------------------------------------*/
/* Initialize all Input -AND- Output Queue variables                 */
/*-------------------------------------------------------------------*/
static void qeth_init_queues(DEVBLK *dev)
{
    qeth_init_queue(dev,0);     /* Initialize ALL Input  Queues      */
    qeth_init_queue(dev,1);     /* Initialize ALL Output Queues      */
}
/*-------------------------------------------------------------------*/
/* Initialize all Input -OR- Output Queue variables                  */
/*-------------------------------------------------------------------*/
static void qeth_init_queue(DEVBLK *dev, int output)
{
int i;
U32 qmask;

    PTT_QETH_TRACE( "initq entry", dev->qdio.i_qcnt, dev->qdio.o_qcnt, output );

    if (output)
    {
        dev->qdio.o_qpos = 0;
        for (i=0; i < QDIO_MAXQ; i++)
            dev->qdio.o_bpos[i] = 0;
        qmask = dev->qdio.o_qmask = ~(0xffffffff >> dev->qdio.o_qcnt);
    }
    else /* input */
    {
        dev->qdio.i_qpos = 0;
        for (i=0; i < QDIO_MAXQ; i++)
            dev->qdio.i_bpos[i] = 0;
        qmask = dev->qdio.i_qmask = ~(0xffffffff >> dev->qdio.i_qcnt);
    }

    DBGTRC(dev, "Initialize %s Queue: qmask(0x%08X)",
        output ? "Output" : "Input", qmask );

    PTT_QETH_TRACE( "initq exit", dev->qdio.i_qcnt, dev->qdio.o_qcnt, qmask );
}


/*-------------------------------------------------------------------*/
/* Signal Adapter Initiate Input                                     */
/*-------------------------------------------------------------------*/
static int qeth_initiate_input(DEVBLK *dev, U32 qmask)
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
OSA_PIME pime;
int rc = 0;

    if (grp->debugmask & DBGQETHSIGA)
        DBGTRC( dev, "SIGA-r qmask(%8.8x)", qmask );

    PTT_QETH_TRACE( "b4 SIGA-r", qmask, dev->qdio.i_qmask, dev->devnum );

    /* Return CC1 if the device is not QDIO active */
    if(!(dev->scsw.flag2 & SCSW2_Q))
    {
        DBGTRC( dev, "SIGA-r: ERROR: QDIO not active" );
        rc = 1;
    }
    else
    {
        /* Send signal to ACTIVATE QUEUES device thread loop */
        memset(&pime, 0, sizeof(OSA_PIME));
        pime.length = 6;
        pime.signal = QDSIG_READ;
        pime.data.qmask = qmask;
        if (grp->debugmask & DBGQETHSIGA)
            DBGTRC( dev, "SIGA-r: sending %s", qsig2str( pime.signal ));
        VERIFY( qeth_write_pipe( DDS(dev)->ppfd[1], &pime ) == 6);
    }

    PTT_QETH_TRACE( "af SIGA-r", qmask, dev->qdio.i_qmask, dev->devnum );

    if (grp->debugmask & DBGQETHSIGA)
        DBGTRC( dev, "SIGA-r rc(%d)", rc );

    return rc;
}


/*-------------------------------------------------------------------*/
/* Signal Adapter Initiate Output/Multiple helper function           */
/*-------------------------------------------------------------------*/
static int qeth_do_initiate_output( DEVBLK *dev, U32 qmask, BYTE sig )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
OSA_PIME pime;

    /* Return CC1 if the device is not QDIO active */
    if(!(dev->scsw.flag2 & SCSW2_Q))
        return 1;

    /* Send signal to ACTIVATE QUEUES device thread loop */
    memset(&pime, 0, sizeof(OSA_PIME));
    pime.length = 6;
    pime.signal = sig;
    pime.data.qmask = qmask;
    if (grp->debugmask & DBGQETHSIGA)
        DBGTRC( dev, "SIGA-o: sending %s", qsig2str( pime.signal ));
    VERIFY( qeth_write_pipe( DDS(dev)->ppfd[1], &pime ) == 6);

    return 0;
}


/*-------------------------------------------------------------------*/
/* Signal Adapter Initiate Output                                    */
/*-------------------------------------------------------------------*/
static int qeth_initiate_output( DEVBLK *dev, U32 qmask )
{
    int rc;
    OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
    if (grp->debugmask & DBGQETHSIGA)
        DBGTRC( dev, "SIGA-w qmask(%8.8x)", qmask );
    PTT_QETH_TRACE( "b4 SIGA-w", qmask, dev->qdio.o_qmask, dev->devnum );

    if ((rc = qeth_do_initiate_output( dev, qmask, QDSIG_WRIT )) == 1)
        DBGTRC( dev, "SIGA-w: ERROR: QDIO not active");

    PTT_QETH_TRACE( "af SIGA-w", qmask, dev->qdio.o_qmask, dev->devnum );
    return rc;
}


/*-------------------------------------------------------------------*/
/* Signal Adapter Initiate Output Multiple                           */
/*-------------------------------------------------------------------*/
static int qeth_initiate_output_mult( DEVBLK *dev, U32 qmask )
{
    int rc;
    OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;
    if (grp->debugmask & DBGQETHSIGA)
        DBGTRC( dev, "SIGA-m qmask(%8.8x)", qmask );
    PTT_QETH_TRACE( "b4 SIGA-m", qmask, dev->qdio.o_qmask, dev->devnum );

    if ((rc = qeth_do_initiate_output( dev, qmask, QDSIG_WRMULT )) == 1)
        DBGTRC( dev, "SIGA-m: ERROR: QDIO not active");

    PTT_QETH_TRACE( "af SIGA-m", qmask, dev->qdio.o_qmask, dev->devnum );
    return rc;
}


/*-------------------------------------------------------------------*/
/* Signal Adapter Sync                                               */
/*-------------------------------------------------------------------*/
static int qeth_do_sync( DEVBLK *dev, U32 oqmask, U32 iqmask )
{
    int rc = 0;

    /* Return CC1 if the device is not QDIO active */
    if(!(dev->scsw.flag2 & SCSW2_Q))
        return 1;

    /* Validate Input and Output Masks */
    oqmask &= ~(0xffffffff >> dev->qdio.o_qcnt);
    iqmask &= ~(0xffffffff >> dev->qdio.i_qcnt);

    DBGTRC( dev, "SIGA-s dev(%4.4x) oqmask(%8.8x), iqmask(%8.8x)",
        dev->devnum, oqmask, iqmask );
    PTT_QETH_TRACE( "b4 SIGA-s", oqmask, iqmask, dev->devnum );

    /* Return CC1 if the device is not QDIO active */
    if(!(dev->scsw.flag2 & SCSW2_Q))
    {
        DBGTRC( dev, "SIGA-s: ERROR: QDIO not active");
        rc = 1;
    }
    else
    {
        /*
        ** The Synchronize Function updates either the adapter's SLSB
        ** or program's SLSB with the other's State Block information.
        ** Buffer states in the program's SLSB indicating control unit
        ** ownership will cause the adapter's SLSB to be updated for
        ** that buffer. Buffers in the adapter's SLSB indicating owner-
        ** ship by the program will cause the program's SLSB to be up-
        ** dated.
        */
        /* FIXME Code missing SIGA-Sync functionality */
//      FIXME("Code missing SIGA-Sync functionality");
    }

    PTT_QETH_TRACE( "af SIGA-s", oqmask, iqmask, dev->devnum );
    return rc;
}


/*-------------------------------------------------------------------*/
/* Process the CM_ENABLE request from the guest.                     */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_cm_enable( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

MPC_PUS *req_pus_01;
MPC_PUS *req_pus_02;

OSA_BHR *rsp_bhr;
MPC_TH  *rsp_th;
MPC_RRH *rsp_rrh;
MPC_PH  *rsp_ph;
MPC_PUK *rsp_puk;
MPC_PUS *rsp_pus_01;
MPC_PUS *rsp_pus_02;

U32 uLength1;
U32 uLength2;
U32 uLength3;
U16 uLength4;

    UNREFERENCED(req_rrh);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* Point to the expected MPC_PUS and check they are present. */
    req_pus_01 = mpc_point_pus( dev, req_puk, PUS_TYPE_01 );
    req_pus_02 = mpc_point_pus( dev, req_puk, PUS_TYPE_02 );
    if( !req_pus_01 || !req_pus_02 )
    {
        /* FIXME Expected pus not present, error message please. */
        DBGTRC(dev, "process_cm_enable: Expected pus not present");
        return NULL;
    }

    /* Copy the guests CM Filter token from request PUS_TYPE_01. */
    memcpy( grp->gtcmfilt, req_pus_01->vc.pus_01.token, MPC_TOKEN_LENGTH );

    // Fix-up various lengths
    uLength4 = SIZE_PUS_01 +                     // first MPC_PUS
               SIZE_PUS_02_C;                    // second MPC_PUS
    uLength3 = SIZE_PUK + uLength4;              // the MPC_PUK and the MPC_PUSs (the data)
    uLength2 = SIZE_TH + SIZE_RRH_1 + SIZE_PH;   // the MPC_TH/MPC_RRH/MPC_PH
    uLength1 = uLength2 + uLength3;              // the MPC_TH/MPC_RRH/MPC_PH and data

    // Allocate a buffer in which the response will be built.
    rsp_bhr = alloc_buffer( dev, uLength1 );
    if (!rsp_bhr)
        return NULL;
    rsp_bhr->content = strdup( dev->dev_data );
    rsp_bhr->datalen = uLength1;

    // Fix-up various pointers
    rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);
    rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th + SIZE_TH);
    rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh + SIZE_RRH_1);
    rsp_puk = (MPC_PUK*)((BYTE*)rsp_ph + SIZE_PH);
    rsp_pus_01 = (MPC_PUS*)((BYTE*)rsp_puk + SIZE_PUK);
    rsp_pus_02 = (MPC_PUS*)((BYTE*)rsp_pus_01 + SIZE_PUS_01);

    // Prepare MPC_TH
    STORE_FW( rsp_th->first4, MPC_TH_FIRST4 );
    STORE_FW( rsp_th->offrrh, SIZE_TH );
    STORE_FW( rsp_th->length, uLength1 );
    STORE_HW( rsp_th->unknown10, 0x0FFC );            /* !!! */
    STORE_HW( rsp_th->numrrh, 1 );

    // Prepare MPC_RRH
    rsp_rrh->type = RRH_TYPE_CM;
    rsp_rrh->proto = PROTOCOL_UNKNOWN;
    STORE_HW( rsp_rrh->numph, 1 );
//  STORE_FW( rsp_rrh->seqnum, ++grp->seqnumis );
    grp->seqnumcm = 0;          /* A new CM connection: its ULP     */
                                /* responses are numbered from 1    */
    STORE_HW( rsp_rrh->offph, SIZE_RRH_1 );
    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
    STORE_F3( rsp_rrh->lenalda, uLength3 );
    rsp_rrh->tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_rrh->token, grp->gtissue, MPC_TOKEN_LENGTH );

    // Prepare MPC_PH
    rsp_ph->locdata = PH_LOC_1;
    STORE_F3( rsp_ph->lendata, uLength3 );
    STORE_FW( rsp_ph->offdata, uLength2 );

    // Prepare MPC_PUK
    STORE_HW( rsp_puk->length, SIZE_PUK );
    rsp_puk->what = PUK_WHAT_41;
    rsp_puk->type = PUK_TYPE_ENABLE;
    STORE_HW( rsp_puk->lenpus, uLength4 );

    // Prepare first MPC_PUS
    STORE_HW( rsp_pus_01->length, SIZE_PUS_01 );
    rsp_pus_01->what = PUS_WHAT_04;
    rsp_pus_01->type = PUS_TYPE_01;
    rsp_pus_01->vc.pus_01.proto = PROTOCOL_UNKNOWN;
    rsp_pus_01->vc.pus_01.unknown05 = 0x04;           /* !!! */
    rsp_pus_01->vc.pus_01.tokenx5 = MPC_TOKEN_X5;
    obtain_lock( &TokenLock );                  // Obtain the tokens lock
    STORE_FW( grp->htcmfilt, uTokenCmFilter );  // Copy the token
    uTokenCmFilter += INCREMENT_TOKEN;          // Increment the token
    release_lock( &TokenLock );                 // Release the tokens lock
    memcpy( rsp_pus_01->vc.pus_01.token, grp->htcmfilt, MPC_TOKEN_LENGTH );

    // Prepare second MPC_PUS (which will contain 8-bytes of nulls)
    STORE_HW( rsp_pus_02->length, SIZE_PUS_02_C );
    rsp_pus_02->what = PUS_WHAT_04;
    rsp_pus_02->type = PUS_TYPE_02;

    return rsp_bhr;
}

/*-------------------------------------------------------------------*/
/* Process the CM_SETUP request from the guest.                      */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_cm_setup( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

MPC_PUS *req_pus_04;
MPC_PUS *req_pus_06;

OSA_BHR *rsp_bhr;
MPC_TH  *rsp_th;
MPC_RRH *rsp_rrh;
MPC_PH  *rsp_ph;
MPC_PUK *rsp_puk;
MPC_PUS *rsp_pus_04;
MPC_PUS *rsp_pus_08;
MPC_PUS *rsp_pus_07;

U32 uLength1;
U32 uLength2;
U32 uLength3;
U16 uLength4;

    UNREFERENCED(req_rrh);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* Point to the expected MPC_PUS and check they are present. */
    req_pus_04 = mpc_point_pus( dev, req_puk, PUS_TYPE_04 );
    req_pus_06 = mpc_point_pus( dev, req_puk, PUS_TYPE_06 );
    if( !req_pus_04 || !req_pus_06 )
    {
        /* FIXME Expected pus not present, error message please. */
        DBGTRC(dev, "process_cm_setup: Expected pus not present");
        return NULL;
    }

    /* Copy the guests CM Connection token from request PUS_TYPE_04. */
    memcpy( grp->gtcmconn, req_pus_04->vc.pus_04.token, MPC_TOKEN_LENGTH );

    // Fix-up various lengths
    uLength4 = SIZE_PUS_04 +                     // first MPC_PUS
               SIZE_PUS_08 +                     // second MPC_PUS
               SIZE_PUS_07;                      // third MPC_PUS
    uLength3 = SIZE_PUK + uLength4;              // the MPC_PUK and the MPC_PUSs (the data)
    uLength2 = SIZE_TH + SIZE_RRH_1 + SIZE_PH;   // the MPC_TH/MPC_RRH/MPC_PH
    uLength1 = uLength2 + uLength3;              // the MPC_TH/MPC_RRH/MPC_PH and data

    // Allocate a buffer in which the response will be built.
    rsp_bhr = alloc_buffer( dev, uLength1 );
    if (!rsp_bhr)
        return NULL;
    rsp_bhr->content = strdup( dev->dev_data );
    rsp_bhr->datalen = uLength1;

    // Fix-up various pointers
    rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);
    rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th + SIZE_TH);
    rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh + SIZE_RRH_1);
    rsp_puk = (MPC_PUK*)((BYTE*)rsp_ph + SIZE_PH);
    rsp_pus_04 = (MPC_PUS*)((BYTE*)rsp_puk + SIZE_PUK);
    rsp_pus_08 = (MPC_PUS*)((BYTE*)rsp_pus_04 + SIZE_PUS_04);
    rsp_pus_07 = (MPC_PUS*)((BYTE*)rsp_pus_08 + SIZE_PUS_08);

    // Prepare MPC_TH
    STORE_FW( rsp_th->first4, MPC_TH_FIRST4 );
    STORE_FW( rsp_th->offrrh, SIZE_TH );
    STORE_FW( rsp_th->length, uLength1 );
    STORE_HW( rsp_th->unknown10, 0x0FFC );            /* !!! */
    STORE_HW( rsp_th->numrrh, 1 );

    // Prepare MPC_RRH
    rsp_rrh->type = RRH_TYPE_CM;
    rsp_rrh->proto = PROTOCOL_UNKNOWN;
    STORE_HW( rsp_rrh->numph, 1 );
//  STORE_FW( rsp_rrh->seqnum, ++grp->seqnumis );
    STORE_HW( rsp_rrh->offph, SIZE_RRH_1 );
    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
    STORE_F3( rsp_rrh->lenalda, uLength3 );
    rsp_rrh->tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_rrh->token, grp->gtissue, MPC_TOKEN_LENGTH );

    // Prepare MPC_PH
    rsp_ph->locdata = PH_LOC_1;
    STORE_F3( rsp_ph->lendata, uLength3 );
    STORE_FW( rsp_ph->offdata, uLength2 );

    // Prepare MPC_PUK
    STORE_HW( rsp_puk->length, SIZE_PUK );
    rsp_puk->what = PUK_WHAT_41;
    rsp_puk->type = PUK_TYPE_CONFIRM;
    STORE_HW( rsp_puk->lenpus, uLength4 );

    // Prepare first MPC_PUS
    STORE_HW( rsp_pus_04->length, SIZE_PUS_04 );
    rsp_pus_04->what = PUS_WHAT_04;
    rsp_pus_04->type = PUS_TYPE_04;
    rsp_pus_04->vc.pus_04.tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_pus_04->vc.pus_04.token, grp->gtcmconn, MPC_TOKEN_LENGTH );

    // Prepare second MPC_PUS
    STORE_HW( rsp_pus_08->length, SIZE_PUS_08 );
    rsp_pus_08->what = PUS_WHAT_04;
    rsp_pus_08->type = PUS_TYPE_08;
    rsp_pus_08->vc.pus_08.tokenx5 = MPC_TOKEN_X5;
    obtain_lock( &TokenLock );                      // Obtain the tokens lock
    STORE_FW( grp->htcmconn, uTokenCmConnection );  // Copy the token
    uTokenCmConnection += INCREMENT_TOKEN;          // Increment the token
    release_lock( &TokenLock );                     // Release the tokens lock
    memcpy( rsp_pus_08->vc.pus_08.token, grp->htcmconn, MPC_TOKEN_LENGTH );

    // Prepare third MPC_PUS
    STORE_HW( rsp_pus_07->length, SIZE_PUS_07 );
    rsp_pus_07->what = PUS_WHAT_04;
    rsp_pus_07->type = PUS_TYPE_07;
//  memcpy( rsp_pus_07->vc.pus_07.unknown04+0, req_pus_06->vc.pus_06.unknown04, 2 );
    STORE_HW( rsp_pus_07->vc.pus_07.unknown04+0, 0x4000 );
    STORE_HW( rsp_pus_07->vc.pus_07.unknown04+2, 0x0000 );

    return rsp_bhr;
}

/*-------------------------------------------------------------------*/
/* Process the CM_TAKEDOWN request from the guest.                   */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_cm_takedown( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

    UNREFERENCED(grp);
    UNREFERENCED(req_rrh);
    UNREFERENCED(req_puk);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* There will be no response. */
    return NULL;
}

/*-------------------------------------------------------------------*/
/* Process the CM_DISABLE request from the guest.                    */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_cm_disable( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

    UNREFERENCED(grp);
    UNREFERENCED(req_rrh);
    UNREFERENCED(req_puk);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* There will be no response. */
    return NULL;
}


/*-------------------------------------------------------------------*/
/* Process the ULP_ENABLE request from the guest to extract values.  */
/*-------------------------------------------------------------------*/
/* There is one ULP_ENABLE request, irrespective of the number of    */
/* data paths, which indicates that all of the data paths will be    */
/* using layer2 or layer3. A ULP_ENABLE response will be returned.   */
static int process_ulp_enable_extract( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

MPC_PUS *req_pus_01;
MPC_PUS *req_pus_0A;

    UNREFERENCED(req_rrh);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* Point to the expected MPC_PUS and check they are present. */
    req_pus_01 = mpc_point_pus( dev, req_puk, PUS_TYPE_01 );
    req_pus_0A = mpc_point_pus( dev, req_puk, PUS_TYPE_0A );
    if( !req_pus_01 || !req_pus_0A )
    {
        /* FIXME Expected pus not present, error message please. */
        DBGTRC(dev, "process_ulp_enable_extract: Expected pus not present");
        return -1;
    }

    /* Remember whether we are using layer2 or layer3. */
    grp->l3 = (req_pus_01->vc.pus_01.proto == PROTOCOL_LAYER3);

    // HHC03800 "%1d:%04X %s: Adapter mode set to %s"
    WRMSG( HHC03800, "I", LCSS_DEVNUM, dev->typname, grp->l3 ? "Layer 3"
                                                             : "Layer 2" );
    /* Clear any registered IP or MAC addresses. */
    unregister_all_ipv4( grp );
    unregister_all_ipv6( grp );
    unregister_all_mac( grp );

    return 0;
}

/*-------------------------------------------------------------------*/
/* Process the ULP_ENABLE request from the guest.                    */
/*-------------------------------------------------------------------*/
/* There is one ULP_ENABLE request, irrespective of the number of    */
/* data paths, which indicates whether the data paths will be using  */
/* layer2 or layer3. A ULP_ENABLE response is returned.              */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_ulp_enable( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

MPC_PUS *req_pus_01;
MPC_PUS *req_pus_0A;

OSA_BHR *rsp_bhr;
MPC_TH  *rsp_th;
MPC_RRH *rsp_rrh;
MPC_PH  *rsp_ph;
MPC_PUK *rsp_puk;
MPC_PUS *rsp_pus_01;
MPC_PUS *rsp_pus_0A;

U16      len_req_pus_0A;
U16      len_rsp_pus_0A;

U32 uLength1;
U32 uLength2;
U32 uLength3;
U16 uLength4;

    UNREFERENCED(req_th);
    UNREFERENCED(req_rrh);

    /* Point to the expected MPC_PUS and check they are present. */
    req_pus_01 = mpc_point_pus( dev, req_puk, PUS_TYPE_01 );
    req_pus_0A = mpc_point_pus( dev, req_puk, PUS_TYPE_0A );
    if( !req_pus_01 || !req_pus_0A )
    {
        /* FIXME Expected pus not present, error message please. */
        DBGTRC(dev, "process_ulp_enable: Expected pus not present");
        return NULL;
    }

    /* Copy the guests ULP Filter token from request PUS_TYPE_01. */
    memcpy( grp->gtulpfilt, req_pus_01->vc.pus_01.token, MPC_TOKEN_LENGTH );

    /* Determine length of request and response PUS_TYPE_0A. */
    len_rsp_pus_0A = SIZE_PUS_0A_B;
    FETCH_HW( len_req_pus_0A, req_pus_0A->length);
    if( len_req_pus_0A > SIZE_PUS_0A_B )
        len_rsp_pus_0A = len_req_pus_0A;

    // Fix-up various lengths
    uLength4 = SIZE_PUS_01 +                     // first MPC_PUS
               len_rsp_pus_0A;                   // second MPC_PUS
    uLength3 = SIZE_PUK + uLength4;              // the MPC_PUK and the MPC_PUSs (the data)
    uLength2 = SIZE_TH + SIZE_RRH_1 + SIZE_PH;   // the MPC_TH/MPC_RRH/MPC_PH
    uLength1 = uLength2 + uLength3;              // the MPC_TH/MPC_RRH/MPC_PH and data

    // Allocate a buffer in which the response will be built.
    rsp_bhr = alloc_buffer( dev, uLength1 );
    if (!rsp_bhr)
        return NULL;
    rsp_bhr->content = strdup( dev->dev_data );
    rsp_bhr->datalen = uLength1;

    // Fix-up various pointers
    rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);
    rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th + SIZE_TH);
    rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh + SIZE_RRH_1);
    rsp_puk = (MPC_PUK*)((BYTE*)rsp_ph + SIZE_PH);
    rsp_pus_01 = (MPC_PUS*)((BYTE*)rsp_puk + SIZE_PUK);
    rsp_pus_0A = (MPC_PUS*)((BYTE*)rsp_pus_01 + SIZE_PUS_01);

    // Prepare MPC_TH
    STORE_FW( rsp_th->first4, MPC_TH_FIRST4 );
    STORE_FW( rsp_th->offrrh, SIZE_TH );
    STORE_FW( rsp_th->length, uLength1 );
    STORE_HW( rsp_th->unknown10, 0x0FFC );            /* !!! */
    STORE_HW( rsp_th->numrrh, 1 );

    // Prepare MPC_RRH
    rsp_rrh->type = RRH_TYPE_ULP;
//  rsp_rrh->proto = PROTOCOL_UNKNOWN;
    rsp_rrh->proto = PROTOCOL_02;
    STORE_HW( rsp_rrh->numph, 1 );
    STORE_FW( rsp_rrh->seqnum, ++grp->seqnumcm );
    memcpy( rsp_rrh->ackseq, req_rrh->seqnum, 4 );
    STORE_HW( rsp_rrh->offph, SIZE_RRH_1 );
    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
    STORE_F3( rsp_rrh->lenalda, uLength3 );
    rsp_rrh->tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_rrh->token, grp->gtcmconn, MPC_TOKEN_LENGTH );

    // Prepare MPC_PH
    rsp_ph->locdata = PH_LOC_1;
    STORE_F3( rsp_ph->lendata, uLength3 );
    STORE_FW( rsp_ph->offdata, uLength2 );

    // Prepare MPC_PUK
    STORE_HW( rsp_puk->length, SIZE_PUK );
    rsp_puk->what = PUK_WHAT_41;
    rsp_puk->type = PUK_TYPE_ENABLE;
    STORE_HW( rsp_puk->lenpus, uLength4 );

    // Prepare first MPC_PUS
    STORE_HW( rsp_pus_01->length, SIZE_PUS_01 );
    rsp_pus_01->what = PUS_WHAT_04;
    rsp_pus_01->type = PUS_TYPE_01;
    rsp_pus_01->vc.pus_01.proto = req_pus_01->vc.pus_01.proto;
    rsp_pus_01->vc.pus_01.unknown05 = 0x04;           /* !!! */
    rsp_pus_01->vc.pus_01.tokenx5 = MPC_TOKEN_X5;
    obtain_lock( &TokenLock );                    // Obtain the tokens lock
    STORE_FW( grp->htulpfilt, uTokenUlpFilter );  // Copy the token
    uTokenUlpFilter += INCREMENT_TOKEN;           // Increment the token
    release_lock( &TokenLock );                   // Release the tokens lock
    memcpy( rsp_pus_01->vc.pus_01.token, grp->htulpfilt, MPC_TOKEN_LENGTH );

    // Prepare second MPC_PUS
    memcpy( rsp_pus_0A, req_pus_0A, len_req_pus_0A );
    STORE_HW( rsp_pus_0A->length, len_rsp_pus_0A );
    STORE_HW( rsp_pus_0A->vc.pus_0A.mtu, grp->uMTU );
    rsp_pus_0A->vc.pus_0A.linktype = QETH_LINK_TYPE_FAST_ETH;

    return rsp_bhr;
}

/*-------------------------------------------------------------------*/
/* Process the ULP_SETUP request from the guest.                     */
/*-------------------------------------------------------------------*/
/* There is one ULP_SETUP request for each of the data paths.        */
/* A ULP_CONFIRM response is returned.                               */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_ulp_setup( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

MPC_PUS *req_pus_04;
//C_PUS *req_pus_05;
MPC_PUS *req_pus_06;
MPC_PUS *req_pus_0B;
U16      len_pus_0B;

OSA_BHR *rsp_bhr;
MPC_TH  *rsp_th;
MPC_RRH *rsp_rrh;
MPC_PH  *rsp_ph;
MPC_PUK *rsp_puk;
MPC_PUS *rsp_pus_04;
MPC_PUS *rsp_pus_08;
MPC_PUS *rsp_pus_07;
MPC_PUS *rsp_pus_0B;

U32 uLength1;
U32 uLength2;
U32 uLength3;
U16 uLength4;

    UNREFERENCED(req_rrh);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* Point to the expected MPC_PUS and check they are present. */
    req_pus_04 = mpc_point_pus( dev, req_puk, PUS_TYPE_04 );
    req_pus_06 = mpc_point_pus( dev, req_puk, PUS_TYPE_06 );
    req_pus_0B = mpc_point_pus( dev, req_puk, PUS_TYPE_0B );
    if( !req_pus_04 || !req_pus_06 || !req_pus_0B )
    {
        /* FIXME Expected pus not present, error message please. */
        DBGTRC(dev, "process_ulp_setup: Expected pus not present");
        return NULL;
    }
    FETCH_HW( len_pus_0B, req_pus_0B->length);

    /* Copy the guests ULP Connection token from request PUS_TYPE_04. */
    /* FIXME: The ULP Connection token is unique for each data path.  */
    /* FIXME: If multiple data paths are ever supported, the token    */
    /* FIXME: needs to be kept in a data path related block, not grp. */
    memcpy( grp->gtulpconn, req_pus_04->vc.pus_04.token, MPC_TOKEN_LENGTH );

    // Fix-up various lengths
    uLength4 = SIZE_PUS_04 +                     // first MPC_PUS
               SIZE_PUS_08 +                     // second MPC_PUS
               SIZE_PUS_07 +                     // third MPC_PUS
               len_pus_0B;                       // fourth MPC_PUS
    uLength3 = SIZE_PUK + uLength4;              // the MPC_PUK and the MPC_PUSs (the data)
    uLength2 = SIZE_TH + SIZE_RRH_1 + SIZE_PH;   // the MPC_TH/MPC_RRH/MPC_PH
    uLength1 = uLength2 + uLength3;              // the MPC_TH/MPC_RRH/MPC_PH and data

    // Allocate a buffer in which the response will be built.
    rsp_bhr = alloc_buffer( dev, uLength1 );
    if (!rsp_bhr)
        return NULL;
    rsp_bhr->content = strdup( dev->dev_data );
    rsp_bhr->datalen = uLength1;

    // Fix-up various pointers
    rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);
    rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th + SIZE_TH);
    rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh + SIZE_RRH_1);
    rsp_puk = (MPC_PUK*)((BYTE*)rsp_ph + SIZE_PH);
    rsp_pus_04 = (MPC_PUS*)((BYTE*)rsp_puk + SIZE_PUK);
    rsp_pus_08 = (MPC_PUS*)((BYTE*)rsp_pus_04 + SIZE_PUS_04);
    rsp_pus_07 = (MPC_PUS*)((BYTE*)rsp_pus_08 + SIZE_PUS_08);
    rsp_pus_0B = (MPC_PUS*)((BYTE*)rsp_pus_07 + SIZE_PUS_07);

    // Prepare MPC_TH
    STORE_FW( rsp_th->first4, MPC_TH_FIRST4 );
    STORE_FW( rsp_th->offrrh, SIZE_TH );
    STORE_FW( rsp_th->length, uLength1 );
    STORE_HW( rsp_th->unknown10, 0x0FFC );            /* !!! */
    STORE_HW( rsp_th->numrrh, 1 );

    // Prepare MPC_RRH
    rsp_rrh->type = RRH_TYPE_ULP;
//  rsp_rrh->proto = PROTOCOL_UNKNOWN;
    rsp_rrh->proto = PROTOCOL_02;
    STORE_HW( rsp_rrh->numph, 1 );
    STORE_FW( rsp_rrh->seqnum, ++grp->seqnumcm );
    memcpy( rsp_rrh->ackseq, req_rrh->seqnum, 4 );
    STORE_HW( rsp_rrh->offph, SIZE_RRH_1 );
    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
    STORE_F3( rsp_rrh->lenalda, uLength3 );
    rsp_rrh->tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_rrh->token, grp->gtcmconn, MPC_TOKEN_LENGTH );

    // Prepare MPC_PH
    rsp_ph->locdata = PH_LOC_1;
    STORE_F3( rsp_ph->lendata, uLength3 );
    STORE_FW( rsp_ph->offdata, uLength2 );

    // Prepare MPC_PUK
    STORE_HW( rsp_puk->length, SIZE_PUK );
    rsp_puk->what = PUK_WHAT_41;
    rsp_puk->type = PUK_TYPE_CONFIRM;
    STORE_HW( rsp_puk->lenpus, uLength4 );

    // Prepare first MPC_PUS
    STORE_HW( rsp_pus_04->length, SIZE_PUS_04 );
    rsp_pus_04->what = PUS_WHAT_04;
    rsp_pus_04->type = PUS_TYPE_04;
    rsp_pus_04->vc.pus_04.tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_pus_04->vc.pus_04.token, grp->gtulpconn, MPC_TOKEN_LENGTH );

    // Prepare second MPC_PUS
    /* FIXME: The ULP Connection tokens need to be unique for each data path. */
    /* FIXME: If multiple data paths are ever supported, grp->htulpconn       */
    /* FIXME: shouldn't be used. something unique is required. Something      */
    /* FIXME: incorporating the data paths device address perhaps? It will    */
    /* FIXME: also need to be kept in a data path related block, not grp.     */
    STORE_HW( rsp_pus_08->length, SIZE_PUS_08 );
    rsp_pus_08->what = PUS_WHAT_04;
    rsp_pus_08->type = PUS_TYPE_08;
    rsp_pus_08->vc.pus_08.tokenx5 = MPC_TOKEN_X5;
    obtain_lock( &TokenLock );                        // Obtain the tokens lock
    STORE_FW( grp->htulpconn, uTokenUlpConnection );  // Copy the token
    uTokenUlpConnection += INCREMENT_TOKEN;           // Increment the token
    release_lock( &TokenLock );                       // Release the tokens lock
    memcpy( rsp_pus_08->vc.pus_08.token, grp->htulpconn, MPC_TOKEN_LENGTH );

    /* Remember this data path's tokens, replacing any earlier set   */
    /* up for the same data device.                                  */
    {
        U16 ddev;
        int i;

        FETCH_HW( ddev, req_pus_0B->vc.pus_0B.ddev );
        for (i = 0; i < grp->ndpath && grp->dpath[i].ddev != ddev; i++);
        if (i < OSA_MAX_DATAPATHS)
        {
            if (i < grp->ndpath)            /* (set up again)       */
                dp_forget_addrs( dev, grp, &grp->dpath[i] );
            grp->dpath[i].ddev = ddev;
            memcpy( grp->dpath[i].htulpconn, grp->htulpconn, MPC_TOKEN_LENGTH );
            memcpy( grp->dpath[i].gtulpconn, grp->gtulpconn, MPC_TOKEN_LENGTH );
            grp->dpath[i].started = 0;      /* (until its STARTLAN) */
            if (i == grp->ndpath)
            {
                grp->dpath[i].proto = 0;    /* (its IPA cmds tell)  */
                grp->ndpath++;
            }
        }

        dp_trace( dev, "DP ULP_SETUP: data device %04X (CUA %02X UA %02X),"
            " guest token %08X, host token %08X, data path %d of %d",
            ddev, req_pus_0B->vc.pus_0B.ddcua, req_pus_0B->vc.pus_0B.ddua,
            dp_token( grp->gtulpconn ), dp_token( grp->htulpconn ),
            i + 1, grp->ndpath );
    }

    // Prepare third MPC_PUS
    STORE_HW( rsp_pus_07->length, SIZE_PUS_07 );
    rsp_pus_07->what = PUS_WHAT_04;
    rsp_pus_07->type = PUS_TYPE_07;
    memcpy( rsp_pus_07->vc.pus_07.unknown04+0, req_pus_06->vc.pus_06.unknown04, 2 );
    STORE_HW( rsp_pus_07->vc.pus_07.unknown04+2, 0x0000 );

    // Prepare fourth MPC_PUS
    memcpy( rsp_pus_0B, req_pus_0B, len_pus_0B );

    return rsp_bhr;
}

/*-------------------------------------------------------------------*/
/* Process the ULP_ACTIVE request from the guest.                    */
/*-------------------------------------------------------------------*/
/* There is one ULP_ACTIVE request for each of the data paths.       */
/* A ULP_ACTIVE response is returned.                                */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_dm_act( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

//C_PUS *req_pus_04;

OSA_BHR *rsp_bhr;
MPC_TH  *rsp_th;
MPC_RRH *rsp_rrh;
MPC_PH  *rsp_ph;
MPC_PUK *rsp_puk;
MPC_PUS *rsp_pus_04;

U32 uLength1;
U32 uLength2;
U32 uLength3;
U16 uLength4;

    UNREFERENCED(req_rrh);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    // Fix-up various lengths
    uLength4 = SIZE_PUS_04;                      // first MPC_PUS
    uLength3 = SIZE_PUK + uLength4;              // the MPC_PUK and the MPC_PUSs (the data)
    uLength2 = SIZE_TH + SIZE_RRH_1 + SIZE_PH;   // the MPC_TH/MPC_RRH/MPC_PH
    uLength1 = uLength2 + uLength3;              // the MPC_TH/MPC_RRH/MPC_PH and data

    // Allocate a buffer in which the response will be built.
    rsp_bhr = alloc_buffer( dev, uLength1 );
    if (!rsp_bhr)
        return NULL;
    rsp_bhr->content = strdup( dev->dev_data );
    rsp_bhr->datalen = uLength1;

    // Fix-up various pointers
    rsp_th = (MPC_TH*)((BYTE*)rsp_bhr + SizeBHR);
    rsp_rrh = (MPC_RRH*)((BYTE*)rsp_th + SIZE_TH);
    rsp_ph = (MPC_PH*)((BYTE*)rsp_rrh + SIZE_RRH_1);
    rsp_puk = (MPC_PUK*)((BYTE*)rsp_ph + SIZE_PH);
    rsp_pus_04 = (MPC_PUS*)((BYTE*)rsp_puk + SIZE_PUK);

    // Prepare MPC_TH
    STORE_FW( rsp_th->first4, MPC_TH_FIRST4 );
    STORE_FW( rsp_th->offrrh, SIZE_TH );
    STORE_FW( rsp_th->length, uLength1 );
    STORE_HW( rsp_th->unknown10, 0x0FFC );            /* !!! */
    STORE_HW( rsp_th->numrrh, 1 );

    // Prepare MPC_RRH
    rsp_rrh->type = RRH_TYPE_ULP;
//  rsp_rrh->proto = PROTOCOL_UNKNOWN;
    rsp_rrh->proto = PROTOCOL_02;
    STORE_HW( rsp_rrh->numph, 1 );
    STORE_FW( rsp_rrh->seqnum, ++grp->seqnumcm );
    memcpy( rsp_rrh->ackseq, req_rrh->seqnum, 4 );
    STORE_HW( rsp_rrh->offph, SIZE_RRH_1 );
    STORE_HW( rsp_rrh->lenfida, (U16)uLength3 );
    STORE_F3( rsp_rrh->lenalda, uLength3 );
    rsp_rrh->tokenx5 = MPC_TOKEN_X5;
    memcpy( rsp_rrh->token, grp->gtcmconn, MPC_TOKEN_LENGTH );

    // Prepare MPC_PH
    rsp_ph->locdata = PH_LOC_1;
    STORE_F3( rsp_ph->lendata, uLength3 );
    STORE_FW( rsp_ph->offdata, uLength2 );

    // Prepare MPC_PUK
    STORE_HW( rsp_puk->length, SIZE_PUK );
    rsp_puk->what = PUK_WHAT_43;
    rsp_puk->type = PUK_TYPE_ACTIVE;
    STORE_HW( rsp_puk->lenpus, uLength4 );

    // Prepare first MPC_PUS
    STORE_HW( rsp_pus_04->length, SIZE_PUS_04 );
    rsp_pus_04->what = PUS_WHAT_04;
    rsp_pus_04->type = PUS_TYPE_04;
    rsp_pus_04->vc.pus_04.tokenx5 = MPC_TOKEN_X5;

    /* The request names the data path by our ULP connection token; */
    /* the response must carry the guest's token for that same path. */
    {
        MPC_PUS*   req_pus_04 = mpc_point_pus( dev, req_puk, PUS_TYPE_04 );
        OSA_DPATH* dp = req_pus_04 ? dp_find( grp, req_pus_04->vc.pus_04.token ) : NULL;

        memcpy( rsp_pus_04->vc.pus_04.token, dp ? dp->gtulpconn : grp->gtulpconn,
                MPC_TOKEN_LENGTH );

        dp_trace( dev, "DP ULP_ACTIVE: host token %08X: data device %04X, guest token %08X",
            req_pus_04 ? dp_token( req_pus_04->vc.pus_04.token ) : 0,
            dp ? dp->ddev : 0xFFFF,
            dp_token( rsp_pus_04->vc.pus_04.token ));
    }

    return rsp_bhr;
}

/*-------------------------------------------------------------------*/
/* Process the ULP_TAKEDOWN request from the guest.                  */
/*-------------------------------------------------------------------*/
/* There is one ULP_TAKEDOWN request for each of the data paths?     */
/* There is no response. If there is only one data path there is     */
/* often no ULP_TAKEDOWN request, just a ULP_DISABLE request.        */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_ulp_takedown( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

    UNREFERENCED(grp);
    UNREFERENCED(req_rrh);
    UNREFERENCED(req_puk);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* There will be no response. */
    return NULL;
}

/*-------------------------------------------------------------------*/
/* Process the ULP_DISABLE request from the guest.                   */
/*-------------------------------------------------------------------*/
/* There is one ULP_DISABLE request, irrespective of the number of   */
/* data paths. There is no response.                                 */
/*-------------------------------------------------------------------*/
static OSA_BHR* process_ulp_disable( DEVBLK* dev, MPC_TH* req_th, MPC_RRH* req_rrh, MPC_PUK* req_puk )
{
OSA_GRP *grp = (OSA_GRP*)dev->group->grp_data;

    UNREFERENCED(req_rrh);
    UNREFERENCED(req_puk);

    /* Display the request MPC_TH etc., maybe. */
    DBGUPD( dev, 1, req_th, 0, FROM_GUEST, "%s: Request", dev->dev_data );

    /* There will be a single MPC_PUS_03 containing the grp->gtcmfilt token */

    /* Disable the TUN interface */
    if (grp->l3)
        qeth_disable_interface( dev, grp );

    /* There will be no response. */
    return NULL;
}


/*--------------------------------------------------------------------*/
/* alloc_buffer(): Allocate storage for a OSA_BHR and data            */
/*--------------------------------------------------------------------*/
static OSA_BHR*  alloc_buffer( DEVBLK* dev, int size )
{
    OSA_BHR*   bhr;                        // OSA_BHR
    int        buflen;                     // Buffer length
    char       etext[40];                  // malloc error text

    // Allocate the buffer.
    buflen = SizeBHR + size;
    bhr = malloc( buflen );                // Allocate the buffer
    if (!bhr)                              // if the allocate was not successful...
    {
        // Report the bad news.
        MSGBUF( etext, "malloc(%d)", buflen );
        // HHC00900 "%1d:%04X %s: error in function %s: %s"
        WRMSG(HHC00900, "E", LCSS_DEVNUM, dev->typname,
                             etext, strerror(errno) );
        return NULL;
    }

    // Clear the buffer.
    memset( bhr, 0, buflen );
    bhr->arealen = size;

    return bhr;
}

/*--------------------------------------------------------------------*/
/* add_buffer_to_chain(): Add OSA_BHR to end of chain.                */
/*--------------------------------------------------------------------*/
static void  add_buffer_to_chain( OSA_BAN* ban, OSA_BHR* bhr )
{
    // Prepare OSA_BHR for adding to chain.
    if (!bhr) return;                      // Any OSA_BHR been passed?
    bhr->next = NULL;                      // Clear the pointer to next OSA_BHR

    // Obtain the buffer chain lock.
    obtain_lock( &ban->lockbhr );

    // Add OSA_BHR to end of chain.
    if (ban->firstbhr)                     // if there are already OSA_BHRs
    {
        ban->lastbhr->next = bhr;          // Add the OSA_BHR to
        ban->lastbhr = bhr;                // the end of the chain
        ban->numbhr++;                     // Increment number of OSA_BHRs
    }
    else
    {
        ban->firstbhr = bhr;               // Make the OSA_BHR
        ban->lastbhr = bhr;                // the only OSA_BHR
        ban->numbhr = 1;                   // on the chain
    }

    // Release the buffer chain lock.
    release_lock( &ban->lockbhr );
}

/*--------------------------------------------------------------------*/
/* remove_buffer_from_chain(): Remove OSA_BHR from start of chain.    */
/*--------------------------------------------------------------------*/
static OSA_BHR*  remove_buffer_from_chain( OSA_BAN* ban )
{
    OSA_BHR*    bhr;                       // OSA_BHR

    // Obtain the buffer chain lock.
    obtain_lock( &ban->lockbhr );

    // Point to first OSA_BHR on the chain.
    bhr = ban->firstbhr;                   // Pointer to first OSA_BHR

    // Remove the first OSA_BHR from the chain, if there is one...
    if (bhr)                               // If there is a OSA_BHR
    {
        ban->firstbhr = bhr->next;         // Make the next the first OSA_BHR
        ban->numbhr--;                     // Decrement number of OSA_BHRs
        bhr->next = NULL;                  // Clear the pointer to next OSA_BHR
        if (!ban->firstbhr)                // if there are no more OSA_BHRs
        {
//          ban->firstbhr = NULL;          // Clear
            ban->lastbhr = NULL;           // the chain
            ban->numbhr = 0;               // pointers and count
        }
    }

    // Release the buffer chain lock.
    release_lock( &ban->lockbhr );

    return bhr;
}

/*--------------------------------------------------------------------*/
/* remove_and_free_any_buffers_on_chain(): Remove and free OSA_BHRs.  */
/*--------------------------------------------------------------------*/
static void  remove_and_free_any_buffers_on_chain( OSA_BAN* ban )
{
    OSA_BHR*    bhr;                       // OSA_BHR

    // Obtain the buffer chain lock.
    obtain_lock( &ban->lockbhr );

    // Remove and free the OSA_BHRs on the chain, if there are any...
    while( ban->firstbhr != NULL )
    {
        bhr = ban->firstbhr;               // Pointer to first OSA_BHR
        ban->firstbhr = bhr->next;         // Make the next the first OSA_BHR
        free( bhr->content );              // Free the buffer content string
        free( bhr );                       // Free the message buffer
    }

    // Reset the chain pointers.
    ban->firstbhr = NULL;                  // Clear
    ban->lastbhr = NULL;                   // the chain
    ban->numbhr = 0;                       // pointers and count

    // Release the buffer chain lock.
    release_lock( &ban->lockbhr );
}


/*--------------------------------------------------------------------*/
/* signal_idx_event():                                                */
/*--------------------------------------------------------------------*/
static void  signal_idx_event( OSA_GRP* grp )
{
    obtain_lock( &grp->qlock );
    {
        signal_condition( &grp->q_idxrt_cond );
    }
    release_lock( &grp->qlock );
}


/*-------------------------------------------------------------------*/
/* Initialize MAC address                                            */
/*-------------------------------------------------------------------*/
static void InitMACAddr( DEVBLK* dev, OSA_GRP* grp )
{
    static const BYTE zeromac[IFHWADDRLEN] = {0};
    char* tthwaddr = NULL;
    BYTE iMAC[ IFHWADDRLEN ];
    char szMAC[3*IFHWADDRLEN] = {0};
    int rc = 0;
#if defined( ENABLE_IPV6 )
    struct in6_addr addr6;
#endif

    /* Do different things for TAP's (layer 2) and TUN's (layer 3) */
    if (!grp->l3) {

        /* Retrieve the MAC Address directly from the TAP interface */
        rc = TUNTAP_GetMACAddr( grp->ttifname, &tthwaddr );

        /* Did we get what we wanted? */
        if (0
            || rc != 0
            || ParseMAC( tthwaddr, iMAC ) != 0
            || memcmp( iMAC, zeromac, IFHWADDRLEN ) == 0
        )
        {
            char* pszMAC;
            UNREFERENCED( dev ); // (unreferenced in non-debug build)
            DBGTRC( dev, "** WARNING ** TUNTAP_GetMACAddr() failed! Using default." );
            build_herc_iface_mac( iMAC, NULL );
            VERIFY( FormatMAC( &pszMAC, iMAC ) == 0);
            free( tthwaddr );
            tthwaddr = pszMAC;
        }

        grp->tthwaddr = strdup( tthwaddr );
        memcpy( grp->iMAC, iMAC, IFHWADDRLEN );
        free( tthwaddr );

#if defined( ENABLE_IPV6 )
        memset( &grp->iaDriveLLAddr6, 0, sizeof(grp->iaDriveLLAddr6) );
        memset( grp->szDriveLLAddr6, 0, sizeof(grp->szDriveLLAddr6) );
#endif

    } else {

        /* If grp->tthwaddr specified a valid MAC address use it, */
        /* otherwise create a MAC address. This MAC address is    */
        /* reported to and used by the guest. The reported MAC    */
        /* is used to create the guests link local IPv6 address.  */
        if (grp->tthwaddr &&
            ParseMAC( grp->tthwaddr, iMAC ) == 0 &&
            memcmp( iMAC, zeromac, IFHWADDRLEN ) != 0)
        {
            memcpy( grp->iMAC, iMAC, IFHWADDRLEN );
        } else {
            free( grp->tthwaddr );
            build_herc_iface_mac( iMAC, NULL );
            MSGBUF( szMAC, "%02x:%02x:%02x:%02x:%02x:%02x",
                    iMAC[0], iMAC[1], iMAC[2], iMAC[3], iMAC[4], iMAC[5] );
            grp->tthwaddr = strdup( szMAC );
            memcpy( grp->iMAC, iMAC, IFHWADDRLEN );
        }

#if defined( ENABLE_IPV6 )
        /* Create a Driver MAC address from the guest's MAC address, */
        /* so that the Driver Link Local address (the guest's IPv6   */
        /* router) is the same every time for the same MAC address,  */
        /* i.e. when the hwaddr option is specified. It must differ  */
        /* from the guest's MAC: flip the low bit of the last byte.  */
        memcpy( iMAC, grp->iMAC, IFHWADDRLEN );
        iMAC[5] ^= 0x01;
        iMAC[0] &= 0xFE;  /* Clear multicast bit. */
        iMAC[0] |= 0x02;  /* Set local assignment bit. */
        memcpy( grp->iaDriveMACAddr, iMAC, IFHWADDRLEN );
        MSGBUF( grp->szDriveMACAddr,
                  "%02x:%02x:%02x:%02x:%02x:%02x",
                  iMAC[0], iMAC[1], iMAC[2], iMAC[3], iMAC[4], iMAC[5] );
        /* Create a Driver Link Local address from the Driver MAC     */
        /* address: its modified EUI-64 interface identifier (RFC     */
        /* 4291), i.e. with the universal/local bit inverted, as the  */
        /* guest builds its own from the guest MAC address.           */
        addr6.s6_addr[0] = 0xFE;
        addr6.s6_addr[1] = 0x80;
        memset( &addr6.s6_addr[2], 0, 6 );
        memcpy( &addr6.s6_addr[8], &iMAC[0], 3 );
        addr6.s6_addr[8] ^= 0x02;   /* Invert the universal/local bit */
        addr6.s6_addr[11] = 0xFF;
        addr6.s6_addr[12] = 0xFE;
        memcpy( &addr6.s6_addr[13], &iMAC[3], 3 );
        memcpy( &grp->iaDriveLLAddr6, &addr6, sizeof(grp->iaDriveLLAddr6) );
        hinet_ntop( AF_INET6, &addr6, grp->szDriveLLAddr6, sizeof(grp->szDriveLLAddr6) );
#endif /* defined( ENABLE_IPV6 ) */
    }
}


/*-------------------------------------------------------------------*/
/* Initialize MTU value                                              */
/*-------------------------------------------------------------------*/
static void InitMTU( DEVBLK* dev, OSA_GRP* grp )
{
    char* ttmtu;
    U16 uMTU;
    int rc = 0;

    /* Retrieve the MTU value directly from the TUNTAP interface */
    rc = TUNTAP_GetMTU( grp->ttifname, &ttmtu );

    /* Did we get what we wanted? */
    if (0
        || rc != 0
        || !(uMTU = (U16) atoi( ttmtu ))
        || uMTU < (60    - 14)
        || uMTU > (65535 - 14)
    )
    {
        UNREFERENCED(dev); /*(unreferenced in non-debug build)*/
        DBGTRC(dev, "** WARNING ** TUNTAP_GetMTU() failed! Using default.");
        free( ttmtu );
        ttmtu = strdup( QETH_DEF_MTU );
        uMTU = (U16) atoi( ttmtu );
    }

    grp->ttmtu = strdup( ttmtu );
    grp->uMTU  = uMTU;

    free( ttmtu );
}


/*-------------------------------------------------------------------*/
/* Validate then convert IPv4 ttnetmask value to ttpfxlen value.     */
/* Returns 0 (zero) if valid and conversion successful, else -1.     */
/*-------------------------------------------------------------------*/
static int  netmask2prefix( char* ttnetmask, char** ttpfxlen )
{
    U32 netmask, mask;
    int pfxlen;
    char cbuf[16];
    netmask = ntohl( inet_addr( ttnetmask ));
    if (netmask == ntohl( INADDR_NONE ) &&
        strcmp( ttnetmask, "255.255.255.255" ) != 0)
        return -1;
    for (pfxlen=0, mask=netmask; mask & 0x80000000; mask <<= 1)
        pfxlen++;
    /* we don't support discontiguous subnets */
    if (netmask != (0xFFFFFFFF << (32-pfxlen)))
        return -1;
    MSGBUF( cbuf, "%d", pfxlen );
    free( *ttpfxlen );
    *ttpfxlen = strdup( cbuf );
    return 0;
}


/*-------------------------------------------------------------------*/
/* Validate then convert IPv4 ttpfxlen value to ttnetmask value.     */
/* Returns 0 (zero) if valid and conversion successful, else -1.     */
/*-------------------------------------------------------------------*/
static int  prefix2netmask( char* ttpfxlen, char** ttnetmask )
{
    struct in_addr addr4;
    char* p;
    int pfxlen;
    /* make sure it's a number from 0 to 32 */
    for (p = ttpfxlen; isdigit((unsigned char)*p); p++) { }
    if (*p || !ttpfxlen[0] || (pfxlen = atoi(ttpfxlen)) > 32)
        return -1;
    addr4.s_addr = ~makepfxmask4( ttpfxlen );
    if (!(p = inet_ntoa( addr4 )))
        return -1;
    free( *ttnetmask );
    *ttnetmask = strdup(p);
    return 0;
}


/*-------------------------------------------------------------------*/
/* Convert IPv4 ttpfxlen to a pfxmask4 mask value.  The passed       */
/* ttpfxlen value is presumed to have been previously validated.     */
/*-------------------------------------------------------------------*/
static U32 makepfxmask4( char* ttpfxlen )
{
    U32 pfxmask4;
    int pfxlen = atoi( ttpfxlen );
    if (pfxlen >= 32)
        pfxmask4 = 0x00000000;
    else if (pfxlen <= 0)
        pfxmask4 = 0xFFFFFFFF;
    else
        pfxmask4 = (0xFFFFFFFF >> pfxlen);
    return htonl( pfxmask4 );
}


/*-------------------------------------------------------------------*/
/* Convert IPv6 ttpfxlen6 to a pfxmask6 mask value.  The passed      */
/* ttpfxlen6 value is presumed to have been previously validated.    */
/*-------------------------------------------------------------------*/
static void makepfxmask6( char* ttpfxlen6, BYTE* pfxmask6 )
{
    if (ttpfxlen6)
    {
        int pfxlen = atoi( ttpfxlen6 );
        int quo = pfxlen / 8;
        int rem = pfxlen % 8;
        if (quo)
            memset( &pfxmask6[0], 0x00, quo );
        if (quo < 16)
        {
            memset( &pfxmask6[quo], 0xFF, 16-quo );
            pfxmask6[quo] = (0xFF >> rem);
        }
    }
    else
        memset( &pfxmask6[0], 0xFF, 16 );
}


#if defined( ENABLE_IPV6 )
/*-------------------------------------------------------------------*/
/* IPv6 Neighbor Discovery (RFC 4861) on behalf of the guest         */
/*-------------------------------------------------------------------*/
/* A layer 3 OSA performs neighbor discovery for its guest, so the   */
/* emulated OSA answers the guest's NDP messages itself:             */
/*                                                                   */
/*  - Neighbor Solicitation (NS): answered with a Neighbor           */
/*    Advertisement (NA) carrying the 'drive' MAC address, both for  */
/*    address resolution (multicast NS) and for reachability checks  */
/*    (unicast NS). DAD probes are not answered, so the guest's DAD  */
/*    succeeds, unless the address is the host's own or the OSA's    */
/*    router address, which are defended.                            */
/*                                                                   */
/*  - Router Solicitation (RS), TUN/utun only (not Windows, not a    */
/*    layer 3 guest on a TAP): answered with a Router Advertisement  */
/*    (RA), which is also sent periodically (see qeth_ra_timer). The */
/*    OSA's 'drive' link-local address is the guest's default        */
/*    router, and the ipaddr6 prefix is the on-link prefix (and      */
/*    autoconfiguration prefix when it's a /64).                     */
/*-------------------------------------------------------------------*/

#define ICMP6_MLD_QUERY     130     /* Multicast Listener Query      */
#define ICMP6_MLD_REPORT    131     /* MLDv1 Report                  */
#define ICMP6_MLD_DONE      132     /* MLDv1 Done                    */
#define ICMP6_ND_RS         133     /* Router Solicitation           */
#define ICMP6_ND_RA         134     /* Router Advertisement          */
#define ICMP6_ND_NS         135     /* Neighbor Solicitation         */
#define ICMP6_ND_NA         136     /* Neighbor Advertisement        */
#define ICMP6_ND_REDIRECT   137     /* Redirect                      */
#define ICMP6_MLD2_REPORT   143     /* MLDv2 Report                  */

#define NA_FLAG_ROUTER      0x80    /* NA: sender is a router        */
#define NA_FLAG_SOLICITED   0x40    /* NA: answer to a NS            */
#define NA_FLAG_OVERRIDE    0x20    /* NA: override cached address   */

#define QETH_RA_INTERVAL    200     /* Unsolicited RA interval (secs)*/
#define QETH_RA_LIFETIME    1800    /* Router lifetime (secs)        */
#define QETH_PFX_VALID      2592000 /* Prefix valid lifetime: 30 days*/
#define QETH_PFX_PREFERRED  604800  /* Prefix preferred life: 7 days */

static const BYTE ip6_unspecified[16] = {0};
static const BYTE ip6_allnodes[16] =
    { 0xFF,0x02,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0x01 };

/*-------------------------------------------------------------------*/
/* Locate the ICMPv6 message in an IPv6 packet                       */
/*-------------------------------------------------------------------*/
/* Returns a pointer to the ICMPv6 header, and its length in         */
/* *icmplen (if not NULL), or NULL if the packet doesn't carry an    */
/* ICMPv6 message. A Hop-by-Hop Options header (as MLD messages      */
/* have) is skipped.                                                 */
static BYTE* locate_icmpv6( IP6FRM* ip6, int pktlen, int* icmplen )
{
    BYTE*  p;
    BYTE   next;
    int    len;
    U16    paylen;

    if (pktlen < (int)sizeof(IP6FRM))
        return NULL;

    FETCH_HW( paylen, ip6->bPayloadLength );
    len = paylen;
    if (len > pktlen - (int)sizeof(IP6FRM))
        return NULL;                        /* truncated packet */

    p    = ip6->bPayload;
    next = ip6->bNextHeader;

    if (next == 0)                          /* Hop-by-Hop Options */
    {
        int hbhlen;
        if (len < 8)
            return NULL;
        hbhlen = (p[1] + 1) * 8;
        if (len < hbhlen)
            return NULL;
        next = p[0];
        p   += hbhlen;
        len -= hbhlen;
    }

    if (next != 58 || len < 4)              /* 58 = ICMPv6 */
        return NULL;

    if (icmplen)
        *icmplen = len;
    return p;
}

/*-------------------------------------------------------------------*/
/* Verify the checksum of an ICMPv6 message from the guest           */
/*-------------------------------------------------------------------*/
static int icmpv6_checksum_ok( IP6FRM* ip6, BYTE* icmp, int icmplen )
{
    BYTE  saved[2];
    BYTE  computed[2];

    /* calculate_icmpv6_checksum needs an even length (or a zero   */
    /* pad byte), and every NDP message is a multiple of 8 bytes.  */
    if (icmplen & 1)
        return 0;

    memcpy( saved, icmp+2, 2 );
    calculate_icmpv6_checksum( ip6, icmp, icmplen );
    memcpy( computed, icmp+2, 2 );
    memcpy( icmp+2, saved, 2 );             /* leave packet as it was */
    return memcmp( saved, computed, 2 ) == 0;
}

/*-------------------------------------------------------------------*/
/* Is the address one of the guest's registered IPv6 addresses?      */
/*-------------------------------------------------------------------*/
static int is_guest_ipv6( OSA_GRP* grp, BYTE* addr )
{
    int i;
    for (i = 0; i < OSA_MAXIPV6; i++)
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE &&
            memcmp( grp->ipaddr6[i].addr, addr, 16 ) == 0)
            return 1;
    return 0;
}

/*-------------------------------------------------------------------*/
/* Queue an ICMPv6 message built by the OSA for the guest            */
/*-------------------------------------------------------------------*/
/* Builds the IPv6 header, computes the ICMPv6 checksum, and adds    */
/* the packet to the layer 3 response chain.                         */
static void queue_icmpv6_to_guest( DEVBLK* dev, OSA_GRP* grp,
                                   const BYTE* src, const BYTE* dst,
                                   const BYTE* icmp, int icmplen )
{
    OSA_BHR*  bhr;
    IP6FRM*   ip6;
    int       pktlen = (int)sizeof(IP6FRM) + icmplen;

    /* (+8: calculate_icmpv6_checksum may read one byte beyond) */
    if (!(bhr = alloc_buffer( dev, pktlen + 8 )))
        return;
    bhr->datalen = pktlen;
    ip6 = (IP6FRM*)((BYTE*)bhr + SizeBHR);

    ip6->bVersTCFlow[0] = 0x60;
    STORE_HW( ip6->bPayloadLength, (U16)icmplen );
    ip6->bNextHeader = 58;                  /* ICMPv6 */
    ip6->bHopLimit   = 255;                 /* required for NDP */
    memcpy( ip6->bSrcAddr, src, 16 );
    memcpy( ip6->bDstAddr, dst, 16 );
    memcpy( ip6->bPayload, icmp, icmplen );
    calculate_icmpv6_checksum( ip6, ip6->bPayload, icmplen );

    /* Pass it on to the guest (with several data devices: on the */
    /* one for IPv6)                                               */
    dp_queue_packet( dev, grp, bhr );
}

/*-------------------------------------------------------------------*/
/* Send a Neighbor Advertisement for 'target' to the guest           */
/*-------------------------------------------------------------------*/
static void send_na( DEVBLK* dev, OSA_GRP* grp, const BYTE* target,
                     const BYTE* dst, BYTE flags )
{
    BYTE  na[32];

    memset( na, 0, sizeof(na) );
    na[0] = ICMP6_ND_NA;
    na[4] = flags;
    memcpy( &na[8], target, 16 );           /* Target address        */
    na[24] = 2;                             /* Target link-layer     */
    na[25] = 1;                             /* address option, 8 B   */
    memcpy( &na[26], grp->iaDriveMACAddr, IFHWADDRLEN );

    /* The advertisement comes from the target address itself */
    queue_icmpv6_to_guest( dev, grp, target, dst, na, (int)sizeof(na) );
}

/*-------------------------------------------------------------------*/
/* Handle a Neighbor Solicitation from the guest                     */
/*-------------------------------------------------------------------*/
static void handle_ns( DEVBLK* dev, OSA_GRP* grp, IP6FRM* ip6,
                       BYTE* icmp, int icmplen )
{
    BYTE*  target = &icmp[8];
    BYTE   solnode[16] =                    /* ff02::1:ffxx:xxxx    */
        { 0xFF,0x02,0,0, 0,0,0,0, 0,0,0,0x01, 0xFF,0,0,0 };

    if (icmplen < 24 || target[0] == 0xFF)  /* (multicast target)    */
        return;
    memcpy( &solnode[13], &target[13], 3 );

    /* Duplicate Address Detection: the guest is probing an address  */
    /* it wants to use. Stay silent, so it gets it, unless the host  */
    /* (ipaddr6) or the OSA's router (drive) address is in use for   */
    /* it: defend those with an unsolicited NA to all nodes.         */
    if (memcmp( ip6->bSrcAddr, ip6_unspecified, 16 ) == 0)
    {
        if ((grp->ttipaddr6 &&
             memcmp( target, grp->confipaddr6, 16 ) == 0) ||
            memcmp( target, &grp->iaDriveLLAddr6, 16 ) == 0)
        {
            send_na( dev, grp, target, ip6_allnodes,
                     NA_FLAG_ROUTER | NA_FLAG_OVERRIDE );
        }
        return;
    }

    /* Only address resolution (to the target's solicited-node       */
    /* multicast address) and reachability confirmation (unicast to  */
    /* the target itself) are answered.                              */
    if (memcmp( ip6->bDstAddr, solnode, 16 ) != 0 &&
        memcmp( ip6->bDstAddr, target, 16 ) != 0)
        return;

    /* The guest's own addresses are its own business */
    if (is_guest_ipv6( grp, target ))
        return;

    /* Everything else on the link is reached through the OSA, which */
    /* forwards it to the host: answer as a router.                  */
    send_na( dev, grp, target, ip6->bSrcAddr,
             NA_FLAG_ROUTER | NA_FLAG_SOLICITED | NA_FLAG_OVERRIDE );
}

#if defined( QETH_IPV6_RA )
/*-------------------------------------------------------------------*/
/* Send a Router Advertisement to the guest                          */
/*-------------------------------------------------------------------*/
/* The OSA's 'drive' link-local address advertises itself as the     */
/* default router, with the interface MTU and, if ipaddr6 has a      */
/* prefix length below 128, that prefix as on-link prefix; a /64     */
/* prefix may also be used for stateless address autoconfiguration. */
/* Nothing is sent if ipaddr6 isn't set: the host has no IPv6        */
/* address to route through then. Nor for a layer 3 guest on a TAP,  */
/* which passes no IPv6 traffic.                                     */
static void send_ra( DEVBLK* dev, OSA_GRP* grp, const BYTE* dst )
{
    BYTE  ra[64];
    int   len = 16;
    int   pfxlen;

    if (!grp->ttipaddr6 || grp->l2tap)
        return;
    pfxlen = grp->ttpfxlen6 ? atoi( grp->ttpfxlen6 ) : 128;

    memset( ra, 0, sizeof(ra) );
    ra[0] = ICMP6_ND_RA;
    ra[4] = 64;                             /* Cur Hop Limit         */
    ra[5] = 0;                              /* M=0, O=0: no DHCPv6   */
    STORE_HW( &ra[6], QETH_RA_LIFETIME );   /* Router Lifetime       */
                                            /* Reachable/Retrans: 0  */
    /* Source link-layer address option */
    ra[len+0] = 1;
    ra[len+1] = 1;
    memcpy( &ra[len+2], grp->iaDriveMACAddr, IFHWADDRLEN );
    len += 8;

    /* MTU option */
    if (grp->uMTU >= 1280)
    {
        ra[len+0] = 5;
        ra[len+1] = 1;
        STORE_FW( &ra[len+4], (U32)grp->uMTU );
        len += 8;
    }

    /* Prefix Information option */
    if (pfxlen > 0 && pfxlen < 128)
    {
        int i;
        ra[len+0] = 3;
        ra[len+1] = 4;
        ra[len+2] = (BYTE)pfxlen;
        ra[len+3] = 0x80                    /* L: on-link            */
                  | (pfxlen == 64 ? 0x40 : 0); /* A: autoconfigure   */
        STORE_FW( &ra[len+4], QETH_PFX_VALID );
        STORE_FW( &ra[len+8], QETH_PFX_PREFERRED );
        for (i = 0; i < 16; i++)            /* the prefix bits only  */
        {
            int bits = pfxlen - i*8;
            BYTE mask = bits >= 8 ? 0xFF :
                        bits <= 0 ? 0x00 : (BYTE)(0xFF << (8 - bits));
            ra[len+16+i] = grp->confipaddr6[i] & mask;
        }
        len += 32;
    }

    queue_icmpv6_to_guest( dev, grp, (BYTE*)&grp->iaDriveLLAddr6,
                           dst, ra, len );
}

/*-------------------------------------------------------------------*/
/* Send unsolicited Router Advertisements                            */
/*-------------------------------------------------------------------*/
/* Called from the ACTIVATE QUEUES loop. The first RA goes out as    */
/* soon as the guest has registered an IPv6 address (i.e. its IPv6   */
/* is up), then one every QETH_RA_INTERVAL seconds.                  */
static void qeth_ra_timer( DEVBLK* dev, OSA_GRP* grp )
{
    time_t now;
    int    i;

    if (!grp->ttipaddr6)
        return;

    now = time( NULL );
    if (grp->ra_last && now - grp->ra_last < QETH_RA_INTERVAL)
        return;

    for (i = 0; i < OSA_MAXIPV6; i++)
        if (grp->ipaddr6[i].type == IPV6_TYPE_INUSE)
            break;
    if (i >= OSA_MAXIPV6)
        return;                             /* guest IPv6 not up yet */

    grp->ra_last = now;
    send_ra( dev, grp, ip6_allnodes );
}
#endif // defined( QETH_IPV6_RA )

#if defined( HAVE_NET_IF_UTUN_H )
/*-------------------------------------------------------------------*/
/* Is the packet a guest NDP or MLD message (for the OSA only)?      */
/*-------------------------------------------------------------------*/
static int is_ndp_or_mld( BYTE* pkt, int pktlen )
{
    BYTE* icmp;

    if (pktlen < (int)sizeof(IP6FRM) || (pkt[0] & 0xF0) != 0x60)
        return 0;
    if (!(icmp = locate_icmpv6( (IP6FRM*)pkt, pktlen, NULL )))
        return 0;

    switch (icmp[0])
    {
    case ICMP6_MLD_QUERY:   case ICMP6_MLD_REPORT:  case ICMP6_MLD_DONE:
    case ICMP6_ND_RS:       case ICMP6_ND_RA:       case ICMP6_ND_NS:
    case ICMP6_ND_NA:       case ICMP6_ND_REDIRECT: case ICMP6_MLD2_REPORT:
        return 1;
    }
    return 0;
}
#endif // defined( HAVE_NET_IF_UTUN_H )

/*-------------------------------------------------------------------*/
/* Process layer 3 ICMPv6 packet from the guest                      */
/*-------------------------------------------------------------------*/
static void process_l3_icmpv6_packet( DEVBLK* dev, OSA_GRP* grp,
                                      IP6FRM* ip6, int pktlen )
{
    BYTE*  icmp;
    int    icmplen;

    if (!(icmp = locate_icmpv6( ip6, pktlen, &icmplen )))
        return;

    switch (icmp[0])
    {
    case ICMP6_ND_NS:
    case ICMP6_ND_RS:
        /* RFC 4861 validity checks */
        if (ip6->bHopLimit != 255 || icmp[1] != 0 ||
            !icmpv6_checksum_ok( ip6, icmp, icmplen ))
        {
            if (grp->debugmask & DBGQETHDROP)
                DBGTRC( dev, "Invalid ICMPv6 type %u ignored", (unsigned)icmp[0] );
            return;
        }
        if (icmp[0] == ICMP6_ND_NS)
            handle_ns( dev, grp, ip6, icmp, icmplen );
#if defined( QETH_IPV6_RA )
        else if (icmplen >= 8)
            send_ra( dev, grp,
                     memcmp( ip6->bSrcAddr, ip6_unspecified, 16 ) == 0
                     ? ip6_allnodes : ip6->bSrcAddr );
#endif
        break;

    default:
        /* MLD, echo, errors, ...: nothing for the OSA to do */
        break;
    }
}
#endif /* defined( ENABLE_IPV6 ) */


#if defined( ENABLE_IPV6 )
/* ------------------------------------------------------------------ */
/*                 calculate_icmpv6_checksum()                        */
/* ------------------------------------------------------------------ */
//
// This is not a general purpose function, it is solely for calculating
// the checksum of ICMPv6 packets sent to the guest on the y-side. The
// following restriction apply:
//
//   1. If the ICMPv6 header and message has a length that is an odd
//      number of bytes they must be followed by a byte containing zero.
//
//   2. Any existing checksum in the ICMPv6 header will be over-written.
//
// The ICMPv6 header and message layout is:
//
//   byte  0    Type: specifies the format of the message.
//   byte  1    Code: further qualifies the message
//   bytes 2-3  Checksum.
//   byte  4-n  Message.
//
// The Hop-by-Hop Options extension header layout is:
//
//   byte  0    Next Header: will be 58 (0x3a), ICMPv6 header.
//   byte  1    Header Extension Length: the header's overall length
//              0 = 8-bytes, 1 = 16-bytes, 2 = 24-bytes, etc.
//   byte  2-n  One or more option fields.
//
void  calculate_icmpv6_checksum( IP6FRM* pIP6FRM, BYTE* pIcmpHdr, int iIcmpLen )
{
    BYTE*      pBytePtr;
    int        i,j;
    U16        uTwobytes;            // Two bytes of data
    U32        uHighhalf;            // High-order half of the checksum
    U32        uChecksum;            // The checksum
    BYTE       bPseudoHeader[40];    //  0-15  Source address
                                     // 16-31  Destination address
                                     // 32-35  Upper-layer packet length
                                     // 36-38  zero
                                     //   39   Next Header (i.e. 58 (0x3a))

    // Clear the checksum in the ICMP header before calculating the checksum.
    STORE_HW( pIcmpHdr+2, 0x0000 );

    // Construct the Psuedo-Header for the checksum calculation.
    memcpy( bPseudoHeader+0, pIP6FRM->bSrcAddr, 16 );
    memcpy( bPseudoHeader+16, pIP6FRM->bDstAddr, 16 );
    STORE_FW( bPseudoHeader+32, iIcmpLen );
    for( i = 36; i <= 38; i++ )
        bPseudoHeader[i] = 0x00;
    bPseudoHeader[39] = 0x3A;

    // Calculate the checksum.
    uChecksum = 0;
    for( i = 0; i <= 38; i += 2 )
    {
        FETCH_HW( uTwobytes, bPseudoHeader+i );
        uChecksum += uTwobytes;
    }
    pBytePtr = pIcmpHdr;                   // Point to the ICMPv6 header.
    j = iIcmpLen;                          // Get the length of the
    j++;                                   // ICMPv6 packet rounded up
    j &= 0xFFFFFFFE;                       // to the next multiple of two.
    for( i = 0; i <= j - 2; i += 2 )
    {
        FETCH_HW( uTwobytes, pBytePtr );
        uChecksum += uTwobytes;
        pBytePtr += 2;
    }
    uHighhalf = uChecksum >> 16;           // Get the high-order half
                                           // of the checksum value.
    uChecksum &= 0x0000FFFF;               // Get the low-order half.
    uChecksum += uHighhalf;                // Add the high-order half
                                           // to the low-order half.
    uHighhalf = uChecksum >> 16;           // Get the high-order half
                                           // of the checksum value again.
    uChecksum &= 0x0000FFFF;               // Get the low-order half.
    uChecksum += uHighhalf;                // Add the high-order half
                                           // to the low-order half again
                                           // to include any carry.
    uChecksum ^= 0xFFFFFFFF;               // Complement the bits.
    uChecksum &= 0x0000FFFF;               // Get a clean checksum.
    uTwobytes = uChecksum;                 // Copy to a two-byte value.

    // Set the checksum in the ICMP header.
    STORE_HW( pIcmpHdr+2, uTwobytes );

}   /* End function  calculate_icmpv6_checksum() */
#endif /* defined( ENABLE_IPV6 ) */


/*-------------------------------------------------------------------*/
/* Very important things                                             */
/*-------------------------------------------------------------------*/

static DEVHND qeth_device_hndinfo =
{
        &qeth_init_handler,            /* Device Initialization      */
        &qeth_execute_ccw,             /* Device CCW execute         */
        &qeth_close_device,            /* Device Close               */
        &qeth_query_device,            /* Device Query               */
        NULL,                          /* Device Extended Query      */
        NULL,                          /* Device Start channel pgm   */
        NULL,                          /* Device End channel pgm     */
        NULL,                          /* Device Resume channel pgm  */
        NULL,                          /* Device Suspend channel pgm */
        &qeth_halt_or_clear,           /* Device Halt channel pgm    */
        NULL,                          /* Device Read                */
        NULL,                          /* Device Write               */
        NULL,                          /* Device Query used          */
        NULL,                          /* Device Reserve             */
        NULL,                          /* Device Release             */
        NULL,                          /* Device Attention           */
        qeth_immed_commands,           /* Immediate CCW Codes        */
        &qeth_initiate_input,          /* Signal Adapter Input       */
        &qeth_initiate_output,         /* Signal Adapter Output      */
        &qeth_do_sync,                 /* Signal Adapter Sync        */
        &qeth_initiate_output_mult,    /* Signal Adapter Output Mult */
        &qeth_ssqd_desc,               /* QDIO subsys desc           */
#if defined( _FEATURE_QDIO_THININT )
        &qeth_set_sci,                 /* QDIO set subchan ind       */
#else
        NULL,                          /* QDIO set subchan ind       */
#endif
        NULL,                          /* Hercules suspend           */
        NULL                           /* Hercules resume            */
};

/* Libtool static name collision resolution */
/* note : lt_dlopen will look for symbol & modulename_LTX_symbol */
#if defined( HDL_USE_LIBTOOL )
#define hdl_ddev hdtqeth_LTX_hdl_ddev
#define hdl_depc hdtqeth_LTX_hdl_depc
#define hdl_reso hdtqeth_LTX_hdl_reso
#define hdl_init hdtqeth_LTX_hdl_init
#define hdl_fini hdtqeth_LTX_hdl_fini
#endif

HDL_DEPENDENCY_SECTION;
{
    HDL_DEPENDENCY( HERCULES );
    HDL_DEPENDENCY( DEVBLK );
    HDL_DEPENDENCY( SYSBLK );

    memcpy( (NED*)&configuration_data[0], &osa_device_ned [0], sizeof( NED ));
    memcpy( (NED*)&configuration_data[1], &osa_ctlunit_ned[0], sizeof( NED ));
    memcpy( (NED*)&configuration_data[2], &osa_token_ned  [0], sizeof( NED ));
    memcpy( (NED*)&configuration_data[3], &osa_general_neq[0], sizeof( NEQ ));

    memcpy( (ND*)&node_data[0], &osa_nd[0], sizeof( ND ));
    memcpy( (ND*)&node_data[1], &osa_nq[0], sizeof( NQ ));
}
END_DEPENDENCY_SECTION


HDL_RESOLVER_SECTION;
{
  #if defined( WIN32 ) && !defined( _MSVC_ ) && !defined( HDL_USE_LIBTOOL )
    #undef sysblk
    HDL_RESOLVE_SYMPTR( psysblk, sysblk );
  #else
    UNREFERENCED( getsym );     // (HDL_RESOLVER_SECTION parameter)
  #endif
}
END_RESOLVER_SECTION


HDL_REGISTER_SECTION;
{
//               Hercules's          Our
//               registered          overriding
//               entry-point         entry-point
//               name                value
#if defined( WIN32 )
  HDL_REGISTER ( debug_tt32_stats,   display_tt32_stats        );
  HDL_REGISTER ( debug_tt32_tracing, enable_tt32_debug_tracing );
#else
  UNREFERENCED( regsym );   // (HDL_REGISTER_SECTION parameter)
#endif
}
END_REGISTER_SECTION


HDL_DEVICE_SECTION;
{
    HDL_DEVICE ( QETH, qeth_device_hndinfo );
    HDL_DEVICE ( OSA,  qeth_device_hndinfo );
    HDL_DEVICE ( OSD,  qeth_device_hndinfo );
}
END_DEVICE_SECTION

#if defined( _MSVC_ ) && defined( NO_QETH_OPTIMIZE )
  #pragma optimize( "", on )            // restore previous settings
#endif
