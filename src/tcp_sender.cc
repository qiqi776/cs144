#include "tcp_sender.hh"
#include "byte_stream.hh"
#include "tcp_config.hh"
#include "tcp_sender_message.hh"
#include "wrapping_integers.hh"
#include <algorithm>
#include <cstdint>

using namespace std;

// How many sequence numbers are outstanding?
uint64_t TCPSender::sequence_numbers_in_flight() const
{
  return next_seqno_ - cur_seqno_;
}

// How many consecutive retransmissions have happened?
uint64_t TCPSender::consecutive_retransmissions() const
{
  return retransmissions_;
}

void TCPSender::push( const TransmitFunction& transmit )
{

  // 计算窗口至少为1，包含 SYN
  const uint64_t effective_window = max<uint64_t>( receiver_window_size_, 1 );

  while ( sequence_numbers_in_flight() < effective_window ) {
    // 连接刚开始需要判断有没有发送带SYN的segment
    TCPSenderMessage msg = make_empty_message();

    uint64_t available_window = effective_window - sequence_numbers_in_flight();

    if ( not syn_sent_ ) {
      msg.SYN = true;
      syn_sent_ = true;
      available_window--;
    }

    // 判断还能否发送，发送窗口的大小
    const uint64_t payload_size
      = min<uint64_t>( { available_window, TCPConfig::MAX_PAYLOAD_SIZE, reader().bytes_buffered() } );

    read( reader(), payload_size, msg.payload );
    available_window -= msg.payload.size();

    // 判断是否发送 FIN
    if ( not fin_sent_ && reader().is_finished() && available_window > 0 ) {
      msg.FIN = true;
    }

    const uint64_t sequence_length = msg.sequence_length();
    // 判断报文是否为0
    if ( sequence_length == 0 ) {
      return;
    }

    const bool stopped = outstanding_.empty();
    outstanding_.push_back( { next_seqno_, msg } );
    transmit( msg );

    // 更新发送状态
    next_seqno_ += sequence_length;
    syn_sent_ = syn_sent_ || msg.SYN;
    fin_sent_ = fin_sent_ || msg.FIN;

    if ( stopped ) {
      timer_ms_ = 0;
      cur_RTO_ms_ = initial_RTO_ms_;
    }
  }
}

TCPSenderMessage TCPSender::make_empty_message() const
{
  TCPSenderMessage msg {};
  msg.seqno = Wrap32::wrap( next_seqno_, isn_ );
  msg.RST = input_.has_error();
  return msg;
}

void TCPSender::receive( const TCPReceiverMessage& msg )
{
  if ( msg.RST ) {
    input_.set_error();
  }
  // 更新窗口大小
  receiver_window_size_ = msg.window_size;
  // 检查 ACK
  if ( not msg.ackno.has_value() ) {
    return;
  }

  const uint64_t abs_ack = msg.ackno->unwrap( isn_, next_seqno_ );
  if ( abs_ack > next_seqno_ || abs_ack <= cur_seqno_ ) {
    return;
  }

  cur_seqno_ = abs_ack;

  while ( not outstanding_.empty() ) {
    const auto& oldest = outstanding_.front();
    const uint64_t segment_end = oldest.abs_seqno + oldest.msg.sequence_length();
    if ( segment_end > abs_ack ) {
      break;
    }
    outstanding_.pop_front();
  }

  timer_ms_ = 0;
  cur_RTO_ms_ = initial_RTO_ms_;
  retransmissions_ = 0;
}

void TCPSender::tick( uint64_t ms_since_last_tick, const TransmitFunction& transmit )
{
  if ( outstanding_.empty() ) {
    return;
  }

  timer_ms_ += ms_since_last_tick;

  if ( timer_ms_ < cur_RTO_ms_ ) {
    return;
  }

  transmit( outstanding_.front().msg );
  timer_ms_ = 0;

  if ( receiver_window_size_ > 0 ) {
    retransmissions_++;
    cur_RTO_ms_ = cur_RTO_ms_ << 1;
  }
}