#ifndef LOKA_WIN32_NATURAL_ANSWER_HPP
#define LOKA_WIN32_NATURAL_ANSWER_HPP

/** A natural size is written only on ANSWERED. Layout retries REFUSED on the
    500 ms measurement clock. A persistent conversion failure (appendUtf8 or a
    size cap) can keep that clock running, one deadline at a time. */
enum Win32NaturalAnswer
{
  WIN32_NATURAL_ANSWERED,
  WIN32_NATURAL_DECLINED,
  WIN32_NATURAL_REFUSED
};

#endif
