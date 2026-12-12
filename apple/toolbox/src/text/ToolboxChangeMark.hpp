#ifndef LOKA_TOOLBOX_CHANGE_MARK_HPP
#define LOKA_TOOLBOX_CHANGE_MARK_HPP

/** Textension 1.0 cannot reattach parked objects. */
inline bool TextensionAdmitsTextStore(unsigned long version, bool nonempty)
{
  return nonempty ? version >= 0x01308000UL : version > 0x01008000UL;
}

/** Latches edits until a successful read. On MLTE 1.3 the text-input action count witnesses every edit. */
class ToolboxChangeMark
{
public:
  explicit ToolboxChangeMark(unsigned long count)
      : baseline_(count),
        edited_(false)
  {
  }
  void observe(unsigned long count)
  {
    if (count != this->baseline_)
    {
      this->baseline_ = count;
      this->edited_ = true;
    }
  }
  void unreadable()
  {
    this->edited_ = true;
  }
  bool pending() const
  {
    return this->edited_;
  }
  bool take()
  {
    const bool result = this->edited_;
    this->edited_ = false;
    return result;
  }

private:
  unsigned long baseline_;
  bool edited_;
};
#endif
