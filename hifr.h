/* HIFR.H       (C) Copyright Roger Bowler, 2013                     */
/*              (C) Copyright Ian Shorter, 2013                      */
/*              Hercules IPV6 struct hifr/ifreq/in6_ifreq support    */
/*                                                                   */
/*   Released under "The Q Public License Version 1"                 */
/*   (http://www.hercules-390.org/herclic.html) as modifications to  */
/*   Hercules.                                                       */

#ifndef __HIFR_H_
#define __HIFR_H_

//---------------------------------------------------------------------
// The 'ifreq' interface request structure
//---------------------------------------------------------------------

#if !defined(OPTION_W32_CTCI) && !defined(HAVE_LINUX_IF_TUN_H) && !defined(HAVE_NET_IF_H)

  struct ifreq
  {
    union
    {
      char ifrn_name[IFNAMSIZ];         // (interface name)
    }
    ifr_ifrn;

    union
    {
      struct sockaddr ifru_addr;        // (IP address)
      struct sockaddr ifru_netmask;     // (network mask)
      struct sockaddr ifru_hwaddr;      // (MAC address)
      short int       ifru_flags;       // (flags)
      int             ifru_mtu;         // (maximum transmission unit)
    }
    ifr_ifru;
  };
  typedef struct ifreq ifreq;

  #define  ifr_name      ifr_ifrn.ifrn_name
  #define  ifr_hwaddr    ifr_ifru.ifru_hwaddr
  #define  ifr_addr      ifr_ifru.ifru_addr
  #define  ifr_netmask   ifr_ifru.ifru_netmask
  #define  ifr_flags     ifr_ifru.ifru_flags
  #define  ifr_mtu       ifr_ifru.ifru_mtu

#endif // !defined(OPTION_W32_CTCI) && !defined(HAVE_LINUX_IF_TUN_H) && !defined(HAVE_NET_IF_H)

//---------------------------------------------------------------------
// The 'in6_ifreq' IPv6 interface request structure
//---------------------------------------------------------------------

#if defined(ENABLE_IPV6)
  #if defined(HAVE_IN6_IFREQ_IFR6_ADDR)
    #if defined(HAVE_LINUX_IPV6_H)
      #include <linux/ipv6.h>
    #elif defined(HAVE_NETINET6_IN6_VAR_H)
      #include <netinet6/in6_var.h>
    #else
      #error HAVE_IN6_IFREQ_IFR6_ADDR is defined but which header to include is undefined!
    #endif
  #else /*!defined(HAVE_IN6_IFREQ_IFR6_ADDR)*/
    struct in6_ifreq {
        struct in6_addr  ifr6_addr;
        U32              ifr6_prefixlen;
        int              ifr6_ifindex;
    };
  #endif /*defined(HAVE_IN6_IFREQ_IFR6_ADDR)*/
#endif /* defined(ENABLE_IPV6) */

//---------------------------------------------------------------------
// The Darwin 'in6_aliasreq' IPv6 address request structure (utun)
//---------------------------------------------------------------------
/*
  macOS configures IPv6 addresses with SIOCAIFADDR_IN6 and a struct
  in6_aliasreq. Both are defined in <netinet6/in6_var.h>, but that
  header can't be included here: it also defines a struct in6_ifreq
  that conflicts with the Linux-layout in6_ifreq defined above. So
  hifr_in6_aliasreq mirrors Darwin's struct field for field, and
  HERC_SIOCAIFADDR_IN6 is built from it exactly as Darwin builds
  SIOCAIFADDR_IN6: _IOW('i', 26, struct in6_aliasreq).
*/
#if defined( HAVE_NET_IF_UTUN_H ) && defined( ENABLE_IPV6 )

  struct hifr_in6_addrlifetime
  {
    time_t     ia6t_expire;       // (valid lifetime expiration time)
    time_t     ia6t_preferred;    // (preferred lifetime expiration)
    u_int32_t  ia6t_vltime;       // (valid lifetime)
    u_int32_t  ia6t_pltime;       // (preferred lifetime)
  };

  struct hifr_in6_aliasreq
  {
    char                 ifra_name[IFNAMSIZ];
    struct sockaddr_in6  ifra_addr;
    struct sockaddr_in6  ifra_dstaddr;
    struct sockaddr_in6  ifra_prefixmask;
    int                  ifra_flags;
    struct hifr_in6_addrlifetime  ifra_lifetime;
  };

  #define HERC_SIOCAIFADDR_IN6        _IOW( 'i', 26, struct hifr_in6_aliasreq )
  #define HERC_ND6_INFINITE_LIFETIME  0xFFFFFFFF

#endif // defined( HAVE_NET_IF_UTUN_H ) && defined( ENABLE_IPV6 )

//---------------------------------------------------------------------
// An IPv6 route through a TUN (Linux) or utun (macOS) interface
//---------------------------------------------------------------------
/*
  An IPv6 route through the TUN or utun interface itself, for a prefix
  or (with a /128) a single host, as 'ip -6 route add <dst>/N dev tunX'
  or 'route -n add -inet6 -prefixlen N <dst> -interface utunX' would
  add it. hercifc turns the request into a SIOCADDRT/SIOCDELRT ioctl
  with a struct in6_rtmsg on Linux, and into a routing socket message
  on macOS: HERC_RTADD6 and HERC_RTDEL6 are request codes between
  Hercules and hercifc only, never ioctls.
*/
#if defined( ENABLE_IPV6 ) &&                                       \
    (defined( HAVE_NET_IF_UTUN_H ) ||                               \
     (defined( __linux__ ) && defined( OPTION_TUNTAP_DELADD_ROUTES )))
  #define HERC_TUN_ROUTE6
#endif

#if defined( HERC_TUN_ROUTE6 )

  struct hifr_rt6req
  {
    char             ifname[IFNAMSIZ];  // (the TUN or utun interface)
    struct in6_addr  dst;               // (prefix or host address)
    int              pfxlen;            // (prefix length, 128 = host)
  };

  #define HERC_RTADD6                 _IOW( 'H', 61, struct hifr_rt6req )
  #define HERC_RTDEL6                 _IOW( 'H', 62, struct hifr_rt6req )

#endif // defined( HERC_TUN_ROUTE6 )

#if defined( HAVE_NET_IF_UTUN_H )

  /*
    The same for IPv4: a route through the utun interface itself, as
    'route -n add -net <dst>/<pfxlen> -interface utunX' would add it
    (a /32 is a host route). HERC_RTADD4 and HERC_RTDEL4 are request
    codes between Hercules and hercifc only, never ioctls.
  */
  struct hifr_rt4req
  {
    char             ifname[IFNAMSIZ];  // (the utun interface)
    struct in_addr   dst;               // (network or host address)
    int              pfxlen;            // (prefix length, 32 = host)
  };

  #define HERC_RTADD4                 _IOW( 'H', 63, struct hifr_rt4req )
  #define HERC_RTDEL4                 _IOW( 'H', 64, struct hifr_rt4req )

#endif // defined( HAVE_NET_IF_UTUN_H )

//---------------------------------------------------------------------
// A proxy ARP or NDP entry for a guest address (QETH 'proxy' option)
//---------------------------------------------------------------------
/*
  Publish a guest address on one of the host's LAN interfaces, so that
  the host answers ARP (IPv4) or Neighbor Solicitations (IPv6) for it
  there and then routes the traffic into the TUN or utun: as
  'ip neigh add proxy <addr> dev <ifname>' would on Linux, or
  'arp -s <addr> <ifname's MAC> pub only' on macOS (IPv4 only: macOS
  can't proxy NDP for an address that is routed into a utun).
  HERC_PROXYADD and HERC_PROXYDEL are request codes between Hercules
  and hercifc only, never ioctls.
*/
#if defined( HAVE_NET_IF_UTUN_H ) ||                                \
    (defined( __linux__ ) && defined( OPTION_TUNTAP_DELADD_ROUTES ))
  #define HERC_TUN_PROXY
#endif

#if defined( HERC_TUN_PROXY )

  struct hifr_proxyreq
  {
    char           ifname[IFNAMSIZ];    // (the host's LAN interface)
    int            af;                  // (AF_INET or AF_INET6)
    unsigned char  addr[16];            // (guest address, 4 or 16 bytes)
  };

  #define HERC_PROXYADD               _IOW( 'H', 65, struct hifr_proxyreq )
  #define HERC_PROXYDEL               _IOW( 'H', 66, struct hifr_proxyreq )

#endif // defined( HERC_TUN_PROXY )

//---------------------------------------------------------------------
//          The INTERNAL Hercules 'hifr' structure
//---------------------------------------------------------------------
/*
  The Hercules ifr (hifr) structure. Why? Because an ifreq structure is
  not large enough to hold inet6 addresses, an in6_ifreq structure is
  needed for them. The hifr structure contains both an ifreq structure
  and an in6_ifreq structure.

  The ifreq structure is the parameter to most of the ioctl requests
  issued by hercifc, with ifrn_name specifying the device to which the
  ioctl request applies, and the ifr_ifru union containing the
  appropriate value for the ioctl.

  When an ioctl request is made to set an inet6 address, an ifreq
  structure is not used; instead an in6_ifreq structure is the
  parameter. The field ifr6_ifindex specifies the device to which the
  ioctl request applies, and the ifr6_addr and ifr6_prefixlen fields
  contain the appropriate values for the ioctl. The ifr6_ifindex value
  is obtained using the ifrn_name value.

  Although the ifrn_name is not used when an in6_ifreq structure is the
  parameter to the ioctl request, it is needed for hercifc to use in
  error messages, etc.

  To distinguish when the in6_ifreq structure is the parameter to the
  ioctl request the field hifr_afamily must contain the value AF_INET6,
  otherwise it should contain the value AF_INET or 4 or 5 as per the
  HIFR_AF_INET* defines below.

  ioctl requests with an ifreq structure as the parameter are made
  using an inet socket, whereas ioctl requests with an in6_ifreq
  structure as the parameter are made using an inet6 socket.

*/
struct hifr
{
    struct ifreq ifreq;
#if defined(ENABLE_IPV6)
    struct in6_ifreq  in6_ifreq;
#endif /*defined(ENABLE_IPV6)*/

#if defined( HAVE_NET_IF_UTUN_H )
    /* Darwin IPv4 aliasing (utun) */
    struct ifaliasreq ifaliasreq;
    /* Darwin IPv4 route through the utun */
    struct hifr_rt4req rt4req;
#if defined( ENABLE_IPV6 )
    /* Darwin IPv6 address (utun) */
    struct hifr_in6_aliasreq in6_aliasreq;
#endif
#endif // defined( HAVE_NET_IF_UTUN_H )

#if defined( HERC_TUN_ROUTE6 )
    /* IPv6 route through the TUN (Linux) or utun (macOS) */
    struct hifr_rt6req rt6req;
#endif

#if defined( HERC_TUN_PROXY )
    /* Proxy ARP/NDP entry on the host's LAN interface */
    struct hifr_proxyreq proxyreq;
#endif

#if defined(__FreeBSD__)
    /* FreeBSD IPv4 aliasing */
    struct in_aliasreq in_aliasreq;
#endif

    /* Selector for which structure is active */
    int               hifr_afamily;
};
typedef struct hifr hifr;

/*-------------------------------------------------------------------*/
/*  Selector values for hifr_afamily                                 */
/*-------------------------------------------------------------------*/

#define HIFR_AF_INET4_IFREQ        AF_INET      /* Linux/BSD IPv4 */
#define HIFR_AF_INET6_IFR6         AF_INET6     /* IPv6 */
#define HIFR_AF_INET4_ALIAS_DARWIN 4            /* macOS ifaliasreq */
#define HIFR_AF_INET4_ALIAS_FREEBSD 5           /* FreeBSD in_aliasreq */
#define HIFR_AF_INET6_ALIAS_DARWIN 6            /* macOS in6_aliasreq */
#define HIFR_AF_INET6_ROUTE        7            /* hifr_rt6req        */
#define HIFR_AF_INET4_ROUTE_DARWIN 8            /* macOS hifr_rt4req  */
#define HIFR_AF_PROXY              9            /* hifr_proxyreq      */

/*-------------------------------------------------------------------*/
/*  Convenience macros (unchanged except where noted)                */
/*-------------------------------------------------------------------*/

#if defined( HAVE_NET_IF_UTUN_H )
    /* Darwin IPv4 aliasing uses struct ifaliasreq */
    #define hifr_name        ifaliasreq.ifra_name
    #define hifr_addr        ifaliasreq.ifra_addr
    #define hifr_netmask     ifaliasreq.ifra_mask
    #define hifr_broadaddr   ifaliasreq.ifra_broadaddr

#elif defined(__sun__) || defined(FREEBSD_OR_NETBSD)
    /* Solaris, FreeBSD, NetBSD use struct ifreq for IPv4 */
    #define hifr_name        ifreq.ifr_name
    #define hifr_addr        ifreq.ifr_ifru.ifru_addr
    #define hifr_netmask     ifreq.ifr_ifru.ifru_netmask
    #define hifr_broadaddr   ifreq.ifr_ifru.ifru_broadaddr

#else
    /* Linux and other generic BSDs */
    #define hifr_name        ifreq.ifr_ifrn.ifrn_name
    #define hifr_addr        ifreq.ifr_ifru.ifru_addr
    #define hifr_netmask     ifreq.ifr_ifru.ifru_netmask
    #define hifr_broadaddr   ifreq.ifr_ifru.ifru_broadaddr
#endif

  #define  hifr_hwaddr     ifreq.ifr_ifru.ifru_hwaddr
#if defined( __FreeBSD__ )
  /* short   ifru_flags[2];                                          */
  #define  hifr_flags      ifreq.ifr_ifru.ifru_flags[0]
#else
  #define  hifr_flags      ifreq.ifr_ifru.ifru_flags
#endif
#if defined( __OpenBSD__ )
  #define  hifr_mtu        ifreq.ifr_ifru.ifru_metric
#else
  #define  hifr_mtu        ifreq.ifr_ifru.ifru_mtu
#endif

#if defined(ENABLE_IPV6)
  #define  hifr6_addr      in6_ifreq.ifr6_addr
  #define  hifr6_prefixlen in6_ifreq.ifr6_prefixlen
  #define  hifr6_ifindex   in6_ifreq.ifr6_ifindex
#endif /* defined(ENABLE_IPV6) */

//---------------------------------------------------------------------
//                  Some handy default values
//---------------------------------------------------------------------

#define DEF_MTU         1500
#define DEF_MTU_STR    "1500"

typedef struct ifreq ifreq;

#endif // __HIFR_H_
