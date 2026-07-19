#include "tcp_receiver.hh"
#include "byte_stream.hh"
#include "debug.hh"
#include "tcp_receiver_message.hh"
#include "tcp_sender_message.hh"
#include "wrapping_integers.hh"
#include <algorithm>
#include <cstdint>
#include <utility>

using namespace std;

void TCPReceiver::receive( TCPSenderMessage message )
{
  if ( message.RST ) {
    reassembler_.reader().set_error();
    return;
  }

  if ( message.SYN ) {
    if ( not isn_.has_value() ) {
      isn_ = message.seqno;
    }
  } else if ( not isn_.has_value() ) {
    return;
  }

  const uint64_t absolute_seqno = message.seqno.unwrap( *isn_, reassembler_.writer().bytes_pushed() );
  if ( not message.SYN && absolute_seqno == 0 ) {
    return;
  }

  const uint64_t stream_index = absolute_seqno + static_cast<uint64_t>( message.SYN ) - 1;
  reassembler_.insert( stream_index, std::move( message.payload ), message.FIN );
}

TCPReceiverMessage TCPReceiver::send() const
{
  TCPReceiverMessage message {};
  if ( isn_.has_value() ) {
    const uint64_t absolute_ackno
      = reassembler_.writer().bytes_pushed() + 1 + static_cast<uint64_t>( reassembler_.writer().is_closed() );
    message.ackno = Wrap32::wrap( absolute_ackno, *isn_ );
  }

  message.window_size
    = static_cast<uint16_t>( std::min<uint64_t>( reassembler_.writer().available_capacity(), UINT16_MAX ) );
  message.RST = reassembler_.reader().has_error();

  return message;
}
