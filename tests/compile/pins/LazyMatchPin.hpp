#ifndef LOKA_TESTS_COMPILE_LAZY_MATCH_PIN_HPP
#define LOKA_TESTS_COMPILE_LAZY_MATCH_PIN_HPP
#include "app/nodes/nestable/LazyMatch.hpp"
using namespace loka::app;
using namespace loka::app::scene;
enum Kind
{
  USER,
  BOT
};
#if defined(PIN_CLASS_KIND)
struct OpaqueOrder
{
};
struct ClassKind
{
#ifdef PIN_IMMUTABLE_KIND
  ClassKind()
      : tag(0)
  {
  }
  const int tag;
#endif
#if defined(PIN_KIND_COPY_PRIVATE) || defined(PIN_KIND_COPY_PUBLIC)
  ClassKind() {}
#ifdef PIN_KIND_COPY_PRIVATE
private:
  friend struct ChatRow;
#endif
  ClassKind(const ClassKind &) {}

public:
#endif
#ifdef PIN_OPAQUE_ORDER
  friend OpaqueOrder operator<(const ClassKind &, const ClassKind &)
  {
    return OpaqueOrder();
  }
#elif defined(PIN_SAFE_BOOL_ORDER)
  struct Order
  {
    typedef void (Order::*SafeBool)() const;
    operator SafeBool() const
    {
      return 0;
    }

  private:
    bool operator||(const Order &) const;
  };
  Order operator<(const ClassKind &) const
  {
    return Order();
  }
#else
  bool operator<(const ClassKind &) const
  {
    return false;
  }
#endif
};
#endif
struct ChatRow
{
#if defined(PIN_CLASS_KIND)
  ClassKind lazyKind() const
  {
    return ClassKind();
  }
#elif defined(PIN_KIND_MISSING)
  Kind kind() const
  {
    return USER;
  }
#elif defined(PIN_KIND_CONST)
  Kind lazyKind()
  {
    return USER;
  }
#elif defined(PIN_KIND_VALUE)
  const Kind &lazyKind() const
  {
    static const Kind value = USER;
    return value;
  }
#elif defined(PIN_KIND_VOID)
  void lazyKind() const {}
#elif defined(PIN_KIND_ORDER)
  struct Unordered
  {
  };
  Unordered lazyKind() const
  {
    return Unordered();
  }
#else
  Kind lazyKind() const
  {
    return USER;
  }
#endif
  bool operator!=(const ChatRow &) const
  {
    return false;
  }
};
template <class U> class Bubble : public ComponentNodeWithProps<U>
{
public:
  explicit Bubble(const U &p)
      : ComponentNodeWithProps<U>(p)
  {
  }
  virtual void composeChildren(NodeComposition &) {}
};
struct First : NodePropsBase<First>
{
  typedef First TypeTag;
  typedef Bubble<First> NodeType;
  explicit First(const ChatRow &) {}
  int lazyHeight(const LazyItemOffer &) const
  {
    return 1;
  }
  bool operator<(const PropsBase &) const
  {
    return false;
  }
};
#ifdef PIN_PROPS_IDENTITY
struct Last : NodePropsBase<First>
#else
struct Last : NodePropsBase<Last>
#endif
{
  typedef Last TypeTag;
#if defined(PIN_COMPONENT)
  typedef Bubble<First> NodeType;
#else
  typedef Bubble<Last> NodeType;
#endif
#if defined(PIN_PROJECTION)
  explicit Last(ChatRow &)
#else
  explicit Last(const ChatRow &)
#endif
  {
  }
#if defined(PIN_HEIGHT_MISSING)
  int height(const LazyItemOffer &) const
  {
    return 2;
  }
#elif defined(PIN_HEIGHT_SIGNATURE)
  short lazyHeight(const LazyItemOffer &) const
  {
    return 2;
  }
#elif defined(PIN_HEIGHT_NONCONST)
  int lazyHeight(const LazyItemOffer &)
  {
    return 2;
  }
#elif defined(PIN_HEIGHT_BYVALUE)
  int lazyHeight(LazyItemOffer) const
  {
    return 2;
  }
#else
  int lazyHeight(const LazyItemOffer &) const
  {
    return 2;
  }
#endif
  bool operator<(const PropsBase &) const
  {
    return false;
  }
};
typedef reservation::Nodes<Bubble<First>, 2> Leaf;
template <int N> struct Leaves
{
  typedef reservation::Nodes<Bubble<First>, 1, typename Leaves<N - 1>::Type> Type;
};
template <> struct Leaves<1>
{
  typedef Leaf Type;
};

#endif
