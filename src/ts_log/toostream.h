#ifndef __UGLY_OSTREAM
#define __UGLY_OSTREAM

#include "core/tolog.h"
#include "core/tora_export.h"

#include <streambuf>
#include <iostream>
#include <string>

/** The stream of the TLOG channels routed to the Logging docklet (see
 *  DOCKLET_LOG in core/tologger.h): what is written is collected up to the
 *  end of a line, and each whole line goes to toLog, which takes lines from
 *  any thread. One stream serves one channel, and a channel's log holds a
 *  lock while a message is written, so a line is not mixed with another. */
class toBuffer : public std::basic_streambuf< char, std::char_traits< char > >
{

    public:

        inline toBuffer()
        {
            //setp(buf, buf + BUF_SIZE);
        }

    protected:

        //// This is called when buffer becomes full. If
        //// buffer is not used, then this is called every
        //// time when characters are put to stream.
        //inline virtual int overflow(int c = std::char_traits< char >::eof())
        //{
        //    putChars(pbase(), pptr());
        //    if (c != Traits::eof()) {
        //        char c2 = c;
        //        // Handle the one character that didn't fit to buffer
        //        putChars(&c2, &c2 + 1);
        //    }
        //    // This tells that buffer is empty again
        //    setp(buf, buf + BUF_SIZE);
        //    return 0;
        //}

        //// This function is called when stream is flushed,
        //// for example when std::endl is put to stream.
        //virtual int sync(void)
        //{
        //    putChars(pbase(), pptr());
        //    setp(buf, buf + BUF_SIZE);
        //    return 0;
        //}

        std::streamsize xsputn(const char * s, std::streamsize n) override
        {
            for (std::streamsize i = 0; i < n; ++i)
                put(s[i]);
            return n;
        }

        int_type overflow(int_type c) override
        {
            if (c != traits_type::eof())
                put(traits_type::to_char_type(c));
            return traits_type::not_eof(c);
        }

    private:

        // For EOF detection
        typedef std::char_traits< char > Traits;

        // Work in no buffer mode. It is also possible to work with buffer.
        ///static size_t const BUF_SIZE = 32;
        ///char buf[BUF_SIZE];

        std::string line;

        void put(char c)
        {
            if (c != '\n')
            {
                line += c;
                return;
            }
            toLog::instance().append(QString::fromLocal8Bit(line.data(), qsizetype(line.size())));
            line.clear();
        }
};

class toOStream : public std::basic_ostream< char, std::char_traits< char > >
{
    public:

        inline toOStream() : std::basic_ostream< char, std::char_traits< char > >(&buf)
        {}

    private:
        toBuffer buf;
};

#endif
