#ifndef LOKA_TESTS_TOOLBOX_TEXT_STORE_HPP
#define LOKA_TESTS_TOOLBOX_TEXT_STORE_HPP
#include "../apple/toolbox/src/text/ToolboxChangeMark.hpp"
#include "support/TestVerify.hpp"

inline void testToolboxTextStoreVersion10()
{
  LOKA_VERIFY(!TextensionAdmitsTextStore(0x01008000UL));
}
inline void testToolboxTextStoreVersion13()
{
  LOKA_VERIFY(TextensionAdmitsTextStore(0x01308000UL));
}
inline void testToolboxTextStoreChangeMark()
{
  ToolboxChangeMark mark(8);
  mark.observe(8);
  LOKA_VERIFY(!mark.take());
  mark.observe(9);
  mark.observe(8);
  LOKA_VERIFY(mark.pending());
  LOKA_VERIFY(mark.pending());
  LOKA_VERIFY(mark.take());
  LOKA_VERIFY(!mark.take());
  mark.observe(8);
  LOKA_VERIFY(!mark.pending());
  mark.observe(7);
  LOKA_VERIFY(mark.take());
  mark.observe(7);
  LOKA_VERIFY(!mark.pending());
}
#endif
