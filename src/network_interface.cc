#include <algorithm>
#include <cstdint>
#include <iostream>
#include <utility>

#include "address.hh"
#include "arp_message.hh"
#include "debug.hh"
#include "ethernet_frame.hh"
#include "ethernet_header.hh"
#include "exception.hh"
#include "helpers.hh"
#include "ipv4_datagram.hh"
#include "network_interface.hh"

using namespace std;

//! \param[in] ethernet_address Ethernet (what ARP calls "hardware") address of the interface
//! \param[in] ip_address IP (what ARP calls "protocol") address of the interface
NetworkInterface::NetworkInterface( string_view name,
                                    shared_ptr<OutputPort> port,
                                    const EthernetAddress& ethernet_address,
                                    const Address& ip_address )
  : name_( name )
  , port_( notnull( "OutputPort", move( port ) ) )
  , ethernet_address_( ethernet_address )
  , ip_address_( ip_address )
{
  cerr << "DEBUG: Network interface has Ethernet address " << to_string( ethernet_address_ ) << " and IP address "
       << ip_address.ip() << "\n";
}

//! \param[in] dgram the IPv4 datagram to be sent
//! \param[in] next_hop the IP address of the interface to send it to (typically a router or default gateway, but
//! may also be another host if directly connected to the same network as the destination) Note: the Address type
//! can be converted to a uint32_t (raw 32-bit IP address) by using the Address::ipv4_numeric() method.
void NetworkInterface::send_datagram( InternetDatagram dgram, const Address& next_hop )
{
  const uint32_t next_hop_ip = next_hop.ipv4_numeric();
  if ( arp_cache_.contains( next_hop_ip ) ) {
    EthernetFrame frame;
    frame.header.src = ethernet_address_;
    frame.header.dst = arp_cache_.at( next_hop_ip ).first;
    frame.header.type = EthernetHeader::TYPE_IPv4;
    frame.payload = serialize( dgram );
    transmit( frame );
    return;
  }

  if ( arp_request_timer_.contains( next_hop_ip )
       && arp_request_timer_.at( next_hop_ip ) >= 5000 ) {
    waiting_datagrams_[next_hop_ip].clear();
  }

  waiting_datagrams_[next_hop_ip].push_back( std::move( dgram ) );
  if ( arp_request_timer_.contains( next_hop_ip ) && arp_request_timer_.at( next_hop_ip ) < 5000 ) {
    return;
  }
  ARPMessage arp_req;
  arp_req.opcode = ARPMessage::OPCODE_REQUEST;
  arp_req.sender_ethernet_address = ethernet_address_;
  arp_req.sender_ip_address       = ip_address_.ipv4_numeric();
  arp_req.target_ethernet_address = {};
  arp_req.target_ip_address       = next_hop_ip;

  EthernetFrame arp_frame;
  arp_frame.header.src  = ethernet_address_;
  arp_frame.header.dst  = ETHERNET_BROADCAST;
  arp_frame.header.type = EthernetHeader::TYPE_ARP;
  arp_frame.payload = serialize(arp_req);
  transmit(arp_frame);

  arp_request_timer_[next_hop_ip] = 0;
}

//! \param[in] frame the incoming Ethernet frame
void NetworkInterface::recv_frame( EthernetFrame frame )
{
  if ( frame.header.dst != ethernet_address_ && frame.header.dst != ETHERNET_BROADCAST ) {
    return;
  }

  if ( frame.header.type == EthernetHeader::TYPE_IPv4 ) {
    InternetDatagram dgram;
    if ( parse( dgram, frame.payload ) ) {
      datagrams_received_.push(std::move(dgram));
    }
    return;
  }

  if ( frame.header.type == EthernetHeader::TYPE_ARP ) {
    ARPMessage arp;
    if ( !parse( arp, frame.payload ) || !arp.supported() ) {
      return;
    }

    arp_cache_[arp.sender_ip_address] = { arp.sender_ethernet_address,0 };
    arp_request_timer_.erase( arp.sender_ip_address );

    if ( arp.opcode == ARPMessage::OPCODE_REQUEST
         && arp.target_ip_address == ip_address_.ipv4_numeric() ) {
      ARPMessage reply;
      reply.opcode                = ARPMessage::OPCODE_REPLY;
      reply.sender_ethernet_address   = ethernet_address_;
      reply.sender_ip_address         = ip_address_.ipv4_numeric();
      reply.target_ethernet_address   = arp.sender_ethernet_address;
      reply.target_ip_address         = arp.sender_ip_address;

      EthernetFrame reply_frame;
      reply_frame.header.src  = ethernet_address_;
      reply_frame.header.dst  = arp.sender_ethernet_address;
      reply_frame.header.type = EthernetHeader::TYPE_ARP;
      reply_frame.payload = serialize( reply );
      transmit( reply_frame );
    }

    if ( waiting_datagrams_.contains( arp.sender_ip_address ) ) {
      for ( auto& dgram : waiting_datagrams_.at( arp.sender_ip_address ) ) {
        EthernetFrame out;
        out.header.src  = ethernet_address_;
        out.header.dst  = arp.sender_ethernet_address;
        out.header.type = EthernetHeader::TYPE_IPv4;
        out.payload = serialize( dgram );
        transmit( out );
      }
      waiting_datagrams_.erase( arp.sender_ip_address );
    }

  }
}

//! \param[in] ms_since_last_tick the number of milliseconds since the last call to this method
void NetworkInterface::tick( const size_t ms_since_last_tick )
{
  for ( auto it = arp_cache_.begin(); it != arp_cache_.end(); ) {
    it->second.second += ms_since_last_tick;
    if ( it->second.second >= 30000 ) {
      it = arp_cache_.erase( it );
    } else {
      it++;
    }
  }
  for ( auto& [ip, elapsed] : arp_request_timer_ ) {
    elapsed += ms_since_last_tick;
    if ( elapsed >= 5000 ) {
      waiting_datagrams_.erase( ip );
    }
  }
}
