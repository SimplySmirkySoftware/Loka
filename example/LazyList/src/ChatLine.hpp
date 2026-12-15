#ifndef LOKA_LAZYLIST_CHAT_LINE_HPP
#define LOKA_LAZYLIST_CHAT_LINE_HPP

#include "CardNode.hpp"
#include "app/nodes/nestable/Box.hpp"
#include "app/nodes/nestable/LazyList.hpp"

namespace lazylist
{
  enum
  {
    kPad = 8,
    kMinRowHeight = 28
  };

  template <CardProps::Kind Kind> class ChatLineNode;
  template <CardProps::Kind Kind> struct ChatLine : loka::app::scene::NodePropsBase<ChatLine<Kind> >
  {
    typedef ChatLine TypeTag;
    typedef ChatLineNode<Kind> NodeType;
    explicit ChatLine(const CardProps &row)
        : text(row.label)
    {
    }
    static loka::app::TextStyle bodyStyle()
    {
      return loka::app::SizeOf(12);
    }
    static loka::app::BlockStyle bodyBlock()
    {
      return loka::app::BlockStyle().wrap(loka::app::TEXT_WRAP_WORD);
    }
    int lazyHeight(const loka::app::LazyItemOffer &offer) const
    {
      int body = 0;
      if (!offer.queryTextHeight(this->text, bodyStyle(), bodyBlock(), offer.width - 2 * kPad, body))
        return 1;
      const int height = kPad + body + kPad;
      return height < kMinRowHeight ? kMinRowHeight : height;
    }
    bool operator<(const loka::app::scene::PropsBase &rhs) const
    {
      return rhs.propsTypeId() == this->propsTypeId()
             && this->text.compare(static_cast<const ChatLine &>(rhs).text) < 0;
    }
    loka::core::String text;
  };
  template <CardProps::Kind Kind> class ChatLineNode : public loka::app::scene::ComponentNodeWithProps<ChatLine<Kind> >
  {
  public:
    explicit ChatLineNode(const ChatLine<Kind> &p)
        : loka::app::scene::ComponentNodeWithProps<ChatLine<Kind> >(p)
    {
      this->state(this->label_, p.text);
    }
    virtual void composeChildren(loka::app::scene::NodeComposition &c)
    {
      using namespace loka::app;
      c.declare(Box().padding(kPad) << (Text(this->label_.state()) + ChatLine<Kind>::bodyStyle()
                                        + ChatLine<Kind>::bodyBlock()));
    }
    virtual void declareBindings(loka::app::scene::BindingToken &)
    {
      if (!this->label_.get().equals(this->props.text))
        this->label_.set(this->props.text);
    }

  private:
    loka::app::scene::NodeState<loka::core::String> label_;
  };

  namespace reservation = loka::app::reservation;
  typedef reservation::Nodes<loka::app::BoxNode, 1, reservation::Nodes<loka::app::TextNode, 1> > ChatBodyNodes;
  typedef reservation::SeatNodes<
      reservation::Nodes<ChatLineNode<CardProps::USER>,
                         1,
                         reservation::Nodes<ChatLineNode<CardProps::BOT>,
                                            1,
                                            reservation::Nodes<ChatLineNode<CardProps::DAY>, 1, ChatBodyNodes> > > >
      ChatSeats;
} // namespace lazylist
#endif
