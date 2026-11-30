#ifndef LOKA_SITE_SHARED_HPP
#define LOKA_SITE_SHARED_HPP

#include "app/doc/CodeBlock.hpp"
#include "app/doc/Table.hpp"

namespace loka_site
{
  namespace doc = loka::app::doc;

  /** Cost: Home and Tour each build this fixed code sample once per mount. */
  inline doc::CodeBlockDefinition bmiSample()
  {
    return doc::CodeBlock("return F()\n"
                          "       << Text(\"BMI Calculator\")\n"
                          "       << Text(\"Height (cm)\")\n"
                          "       << EditText(heightInput)\n"
                          "       << Text(\"Weight (kg)\")\n"
                          "       << EditText(weightInput)\n"
                          "       << Text(bmiResult);");
  }

  /** Cost: Home and Tour each build this table's header and four data rows once per mount. */
  inline doc::table_detail::Stage<3, 3> targetEnvironments()
  {
    return doc::Table() | doc::Row | "Platform" | "Status" | "Details"

           | doc::Row | "Classic Mac OS / Toolbox" | "active" | "Retro68 targets System 7 or later on 68k and PowerPC."

           | doc::Row | "macOS / Cocoa" | "active" | "Targets Mac OS X 10.4 Tiger or newer. On PowerPC, G3 or newer."

           | doc::Row | "Modern Windows" | "active" | "Native Win32 UI"

           | doc::Row | "Linux / WSL" | "headless" | "Headless tests for core and the Flow DSL.";
  }
} // namespace loka_site
#endif
