#include "reassembler.hh"
#include <cstdint>
#include <iterator>
#include <utility>

using namespace std;

void Reassembler::insert( uint64_t first_index, string data, bool is_last_substring )
{
  // 如果是最后一个子串，记录整个字节流的结束位置
  if ( is_last_substring ) {
    eof_index_ = first_index + data.size();
  }

  // 计算 Reassembler 可接受的数据窗口大小
  const uint64_t acceptable = next_unassembled_ + output_.writer().available_capacity();

  // 删除子串已经组装过的前缀
  if ( first_index < next_unassembled_ ) {
    const uint64_t bytes_to_skip = next_unassembled_ - first_index;
    if ( bytes_to_skip >= data.size() ) {
      data.clear();
    } else {
      data.erase( 0, bytes_to_skip );
      first_index = next_unassembled_;
    }
  }

  // 裁掉超过窗口的部分
  if ( first_index >= acceptable ) {
    data.clear();
  } else {
    const uint64_t len = acceptable - first_index;
    if ( data.size() > len ) {
      data.resize( len );
    }
  }

  if ( not data.empty() ) {
    uint64_t start = first_index;
    uint64_t end = start + data.size();
    string merged = move( data );

    // 找到第一个起点大于等于start的区间
    auto segment = pending_.lower_bound( start );
    if ( segment != pending_.begin() ) {
      auto previous = prev( segment );
      const uint64_t previous_end = previous->first + previous->second.size();
      if ( previous_end >= start ) {
        segment = previous;
      }
    }

    // 从第一个可能相交的区间开始合并
    while ( segment != pending_.end() && segment->first <= end ) {
      const uint64_t old_start = segment->first;
      const uint64_t old_end = old_start + segment->second.size();

      if ( old_start < start ) {
        merged.insert( 0, segment->second.substr( 0, start - old_start ) );
        start = old_start;
      }

      if ( old_end > end ) {
        merged.append( segment->second.substr( end - old_start ) );
        end = old_end;
      }
      pending_bytes_ -= segment->second.size();
      segment = pending_.erase( segment );
    }
    pending_bytes_ += merged.size();
    pending_.emplace( start, move( merged ) );
  }

  // 将所有连续数据放入 bytestream
  while ( true ) {
    auto ready = pending_.find( next_unassembled_ );
    if ( ready == pending_.end() ) {
      break;
    }
    const uint64_t len = ready->second.size();
    output_.writer().push( move( ready->second ) );
    next_unassembled_ += len;
    pending_bytes_ -= len;
    pending_.erase( ready );
  }
  if ( eof_index_.has_value() && next_unassembled_ == *eof_index_ ) {
    output_.writer().close();
  }
}

// How many bytes are stored in the Reassembler itself?
// This function is for testing only; don't add extra state to support it.
uint64_t Reassembler::count_bytes_pending() const
{
  return pending_bytes_;
}
