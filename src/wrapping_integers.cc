#include "wrapping_integers.hh"
#include "debug.hh"
#include <cstdint>

using namespace std;

Wrap32 Wrap32::wrap( uint64_t n, Wrap32 zero_point )
{
  return zero_point + static_cast<uint32_t>( n );
}

uint64_t Wrap32::unwrap( Wrap32 zero_point, uint64_t checkpoint ) const
{
  constexpr uint64_t m = uint64_t { 1 } << 32;
  constexpr uint64_t hm = m >> 1;

  const uint64_t offset = static_cast<uint32_t>( raw_value_ - zero_point.raw_value_ );
  uint64_t candidate = ( checkpoint & ~( m - 1 ) ) + offset;

  if ( candidate > checkpoint && candidate - checkpoint > hm && candidate >= m ) {
    candidate -= m;
  } else if ( candidate <= checkpoint && checkpoint - candidate > hm && candidate <= UINT64_MAX - m ) {
    candidate += m;
  }
  return candidate;
}
