#include "router.hh"
#include "debug.hh"
#include "ipv4_datagram.hh"

#include <iostream>

using namespace std;

// route_prefix: The "up-to-32-bit" IPv4 address prefix to match the datagram's destination address against
// prefix_length: For this route to be applicable, how many high-order (most-significant) bits of
//    the route_prefix will need to match the corresponding bits of the datagram's destination address?
// next_hop: The IP address of the next hop. Will be empty if the network is directly attached to the router (in
//    which case, the next hop address should be the datagram's final destination).
// interface_num: The index of the interface to send the datagram out on.
void Router::add_route( const uint32_t route_prefix,
                        const uint8_t prefix_length,
                        const optional<Address> next_hop,
                        const size_t interface_num )
{
  route_list_.push_back( RouteEntry { .route_prefix = route_prefix,
                                      .prefix_length = prefix_length,
                                      .next_hop = next_hop,
                                      .interface_num = interface_num } );
}

// Go through all the interfaces, and route every incoming datagram to its proper outgoing interface.
void Router::route()
{
  for ( auto& iface : interfaces_ ) {
    auto& queue = iface->datagrams_received();
    while ( !queue.empty() ) {
      InternetDatagram dgram = queue.front();
      queue.pop();
      if ( dgram.header.ttl <= 1 ) {
        continue;
      }

      dgram.header.ttl--;
      dgram.header.compute_checksum();
      const RouteEntry* best = nullptr;
      for ( const auto& entry : route_list_ ) {
        if ( ( entry.prefix_length == 0 )
             || ( ( dgram.header.dst ^ entry.route_prefix ) >> ( 32 - entry.prefix_length ) ) == 0 ) {
          if ( best == nullptr || entry.prefix_length > best->prefix_length ) {
            best = &entry;
          }
        }
      }
      if ( best == nullptr ) {
        continue;
      }
      Address hop = best->next_hop.value_or( Address::from_ipv4_numeric( dgram.header.dst ) );
      interfaces_.at( best->interface_num )->send_datagram( dgram, hop );
    }
  }
}
