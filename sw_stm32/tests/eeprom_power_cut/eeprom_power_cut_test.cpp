// After a power cut at any point every setting must still be there, with its
// old value (or the new one for the setting being written).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/mman.h>
#include <map>
#include <vector>
#include <string>
#include "persistent_data.h"
#include "persistent_data_file.h"

#define PAGE_0_HEAD ((uint32_t *)0x080C0000)
#define PAGE_1_HEAD ((uint32_t *)0x080E0000)
#define PAGE_SIZE_BYTES 0x20000
#define PAGE_SIZE_WORDS (PAGE_SIZE_BYTES / 4)
#define FLASH_BYTES (2 * PAGE_SIZE_BYTES)
#define ASSERT(x) do { if( !(x)) { printf( "ASSERT line %d\n", __LINE__); exit(1); } } while(0)

struct power_cut {};
static long operations;		// flash words written and erases so far
static long cut_at = -1;	// the operation during which the power fails
static unsigned erase_style;	// what a half done erase leaves behind

void FLASH_write( uint32_t * dest, uint32_t * source, unsigned n_words, bool)
{
  while( n_words--)
    {
      if( operations++ == cut_at)
	throw power_cut();
      *dest++ &= *source++; // flash can only clear bits
    }
}

bool erase_sector( unsigned sector)
{
  uint32_t * page = sector ? PAGE_1_HEAD : PAGE_0_HEAD;
  bool is_erased = true;
  for( unsigned i = 0; i < PAGE_SIZE_WORDS; ++i)
    if( page[i] != 0xffffffff)
      is_erased = false;
  if( is_erased)
    return true;
  if( operations++ == cut_at)
    {
      if( erase_style == 1) // lower half erased
	memset( page, 0xff, PAGE_SIZE_BYTES / 2);
      else if( erase_style == 2) // some bits already back to one
	for( unsigned i = 0; i < PAGE_SIZE_WORDS; ++i)
	  if( page[i] != 0xffffffff)
	    page[i] |= (uint32_t)rand();
      throw power_cut(); // style 0: nothing erased yet
    }
  memset( page, 0xff, PAGE_SIZE_BYTES);
  return true;
}

static EEPROM_file_system <LOWEST_UNUSED_EEPROM_ID> permanent_data_file;
static bool import_legacy_EEPROM_data( uint32_t *, unsigned) { printf( "legacy import\n"); exit(1); }

#include "page_swap.inc"
#include "startup.inc"

typedef std::map<unsigned, std::vector<uint32_t> > settings_t; // size 0: 8 bit value

static void store( unsigned id, const std::vector<uint32_t> & value)
{
  if( value.size() == 1 && value[0] < 0x100 && (id % 3) == 0)
    permanent_data_file.store_data( id, (uint8_t)value[0]);
  else
    permanent_data_file.store_data( id, value.size(), value.data());
}

static bool holds( unsigned id, const std::vector<uint32_t> & value)
{
  if( value.size() == 1 && value[0] < 0x100 && (id % 3) == 0)
    {
      uint8_t read;
      return permanent_data_file.retrieve_data( id, read) && read == value[0];
    }
  std::vector<uint32_t> read( value.size());
  return permanent_data_file.retrieve_data( id, read.size(), read.data()) && read == value;
}

static std::vector<uint32_t> make_value( unsigned id, unsigned generation)
{
  if( (id % 3) == 0)
    return std::vector<uint32_t>( 1, (id + generation) & 0xff);
  std::vector<uint32_t> v( (id % 3) == 1 ? 1 : 5);
  for( unsigned i = 0; i < v.size(); ++i)
    v[i] = 0x40000000 + id * 0x1000 + generation * 0x10 + i;
  return v;
}

// every second id, several generations, so that a swap has something to compact
static uint32_t * start_page = PAGE_0_HEAD;

static settings_t fill( void)
{
  memset( PAGE_0_HEAD, 0xff, FLASH_BYTES);
  permanent_data_file.set_memory_virgin( start_page, start_page + PAGE_SIZE_WORDS);
  settings_t expected;
  for( unsigned generation = 0; generation < 4; ++generation)
    for( unsigned id = 1; id < LOWEST_UNUSED_EEPROM_ID; id += 2)
      {
	expected[id] = make_value( id, generation);
	store( id, expected[id]);
      }
  return expected;
}

static void boot( void)
{
  permanent_data_file = EEPROM_file_system <LOWEST_UNUSED_EEPROM_ID>();
  recover_and_initialize_flash();
}

static unsigned failures;

static void check( const settings_t & expected, unsigned changed_id,
		   const std::vector<uint32_t> & new_value, const char * when, long first, long second)
{
  unsigned lost = 0;
  for( settings_t::const_iterator it = expected.begin(); it != expected.end(); ++it)
    if( not holds( it->first, it->second)
	&& not (it->first == changed_id && holds( it->first, new_value)))
      ++lost;
  // and the box must still be able to save
  std::vector<uint32_t> probe = make_value( 1, 9);
  store( 1, probe);
  bool writable = holds( 1, probe);
  if( lost || not writable)
    if( failures++ < 10)
      printf( "%s, cut at %ld / %ld style %u: %u of %u settings lost, %swritable\n",
	      when, first, second, erase_style, lost, (unsigned)expected.size(),
	      writable ? "" : "not ");
}

int main( int argc, char ** argv)
{
  std::string scenario = argc > 1 ? argv[1] : "";
  void * flash = mmap( (void *)PAGE_0_HEAD, FLASH_BYTES, PROT_READ | PROT_WRITE,
		       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  ASSERT( flash == (void *)PAGE_0_HEAD);
  std::vector<uint8_t> image( FLASH_BYTES);
  unsigned cuts = 0;
  const std::vector<uint32_t> nothing;

  if( scenario == "write") // power cut while one setting is saved
    {
      for( unsigned id = 1; id < LOWEST_UNUSED_EEPROM_ID; ++id) // old and never stored ids
	for( long n = 0; n < 6; ++n)
	  {
	    settings_t expected = fill();
	    std::vector<uint32_t> value = make_value( id, 7);
	    operations = 0, cut_at = n;
	    try { store( id, value); cut_at = -1; break; }
	    catch( power_cut &) { ++cuts; }
	    cut_at = -1;
	    boot();
	    check( expected, id, value, "write", id, n);
	  }
    }
  else // page_swap: one cut. recovery: a second cut during the following start
    for( unsigned page = 0; page < 2; ++page) // swap in both directions
    {
      start_page = page ? PAGE_1_HEAD : PAGE_0_HEAD;
      settings_t expected = fill();
      memcpy( image.data(), flash, FLASH_BYTES);
      operations = 0, cut_at = -1;
      permanent_data_file.set_memory_to_existing_data( start_page, start_page + PAGE_SIZE_WORDS);
      file_system_page_swap();
      long swap_operations = operations;
      boot();
      check( expected, 0, nothing, "no cut", 0, 0);

      for( erase_style = 0; erase_style < 3; ++erase_style)
	for( long first = 0; first < swap_operations; ++first)
	  {
	    memcpy( flash, image.data(), FLASH_BYTES);
	    permanent_data_file.set_memory_to_existing_data( start_page, start_page + PAGE_SIZE_WORDS);
	    operations = 0, cut_at = first;
	    try { file_system_page_swap(); }
	    catch( power_cut &) { ++cuts; }
	    if( scenario == "page_swap")
	      {
		cut_at = -1;
		boot();
		check( expected, 0, nothing, "swap", first, -1);
		continue;
	      }
	    std::vector<uint8_t> after_first( (uint8_t *)flash, (uint8_t *)flash + FLASH_BYTES);
	    for( long second = 0; ; ++second)
	      {
		memcpy( flash, after_first.data(), FLASH_BYTES);
		operations = 0, cut_at = second;
		bool cut = false;
		try { boot(); }
		catch( power_cut &) { cut = true; ++cuts; }
		cut_at = -1;
		if( not cut)
		  break;
		boot();
		check( expected, 0, nothing, "recovery", first, second);
	      }
	  }
    }
  printf( "%s: %u power cuts, %u bad outcomes\n", scenario.c_str(), cuts, failures);
  return failures || cuts == 0;
}
