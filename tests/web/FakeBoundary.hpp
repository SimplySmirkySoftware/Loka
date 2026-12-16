#ifndef LOKA_WEB_FAKE_BOUNDARY_HPP
#define LOKA_WEB_FAKE_BOUNDARY_HPP
#include "WebBoundary.hpp"
#include "core/Frame.hpp"
#include <utility>
#include <map>
#include <string>
#include <vector>
namespace webtest
{
  /** Immutable observation of the adapter's last selection publication. */
  class PopupSelection
  {
  public:
    PopupSelection(bool controlled = false, int index = -1)
        : controlled_(controlled),
          index_(index)
    {
    }
    bool controlled() const
    {
      return this->controlled_;
    }
    int index() const
    {
      return this->index_;
    }

  private:
    bool controlled_;
    int index_;
  };
  struct Resource
  {
    Resource()
        : kind(0),
          parent(0),
          hidden(true),
          enabled(true),
          projected(true),
          revoked(false),
          width(0),
          height(0),
          x(0),
          y(0),
          documentWidth(0),
          extent(0),
          originX(0),
          originY(0)
    {
    }
    int kind;
    uint32_t parent;
    bool hidden, enabled, projected, revoked;
    int width, height;
    int x, y, documentWidth, extent, originX;
    double originY;
    std::string text;
    std::vector<int> runs;
    std::pair<loka::core::Frame, int> cardBody;
    PopupSelection selection;
    std::vector<std::string> options;
    std::vector<bool> optionDisabled;
  };
  struct Task
  {
    Task()
        : callback(0),
          session(0),
          kind(0),
          ms(0),
          cancelled(false)
    {
    }
    WebWakeCallback callback;
    void *session;
    int kind;
    double ms;
    bool cancelled;
  };
  extern std::map<uint32_t, Resource> resources;
  extern std::map<unsigned, Task> tasks;
  extern std::vector<std::string> calls;
  extern unsigned completed, failCreate, failHidden, failTextAdmit, failTextStyle;
  extern void (*probe)(const char *, uint32_t);
  extern unsigned measureCalls, metricCalls, measureBytes, textBuilds, textScans;
  extern int failMeasure, measureStatus, measuredWidth;
  extern int failMetrics, failAdvance, metricAscent, metricDescent;
  extern std::vector<std::vector<int> > metricDescriptors, advanceDescriptors;
  extern std::vector<std::string> measurementOrder, measuredText;
  extern double endAdjustment;
  extern int scrollStatus, appliedX, appliedY, gutterVertical, gutterHorizontal;
  extern bool geometryMeasurable, textService;
  extern int skinSelection;
  extern unsigned skinPulls;
  /** Opt-in oracle rows owned by the fake; reset removes all overrides.
      Cost: test setup writes one row; each measurement does one keyed lookup. */
  typedef std::vector<int> MetricKey;
  typedef std::pair<MetricKey, std::string> RangeKey;
  extern std::map<MetricKey, std::pair<int, int> > descriptorMetrics;
  extern std::map<RangeKey, int> rangeWidths;
  extern int runsStatus;
  extern unsigned runsCalls;
  void reset();
  void fire(unsigned handle, double now);
  unsigned task(int kind);
  uint32_t token(int kind);
} // namespace webtest
#endif
