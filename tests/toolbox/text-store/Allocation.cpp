// Compile the normal Classic operators with a vehicle-only admission check at their pool.
#include "ViewProbe.hpp"
#include "core/SmallObjectPool.hpp"
#include "ToolboxSmallObjectPool.hpp"
#include "ToolboxMemorySource.hpp"
#include "ToolboxOutOfMemory.hpp"
#include <cstdlib>
#include <new>
#include <string>
namespace loka
{
  namespace core
  {
    template <class Source> class ProbePool : public SmallObjectPool<Source>
    {
    public:
      void *allocate(std::size_t size)
      {
        return view_probe::forbidden() ? 0 : SmallObjectPool<Source>::allocate(size);
      }
    };
  } // namespace core
} // namespace loka
#define SmallObjectPool ProbePool
#include "ToolboxOperatorNew.cpp"
