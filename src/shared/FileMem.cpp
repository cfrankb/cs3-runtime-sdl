/*
    LGCK Builder Runtime
    Copyright (C) 1999, 2016, 2025  Francois Blanchette

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "FileMem.h"
#include <cstring>

CFileMem::CFileMem()
{
    m_ptr = 0;
    m_mode = "rb";
}

CFileMem::~CFileMem()
{
    close();
}

void CFileMem::append(const void *data, size_t size)
{
    const size_t newSize = m_ptr + size;
    if (newSize > m_buffer.size())
        m_buffer.resize(newSize);

    memcpy(m_buffer.data() + m_ptr, data, size);
    m_ptr += size;
}

bool CFileMem::operator>>(int &n)
{
    return read(&n, sizeof(n));
}

bool CFileMem::operator<<(int n)
{
    return write(&n, sizeof(n));
}

int CFileMem::read(void *buf, int size)
{
    if (m_mode.find('r') == std::string::npos)
        return IFILE_NOT_OK;
    if (size < 0)
        return IFILE_NOT_OK;
    int leftBytes = m_buffer.size() - m_ptr;
    if (leftBytes >= size)
    {
        memcpy(buf, &m_buffer[m_ptr], size);
        m_ptr += size;
        return IFILE_OK;
    }
    else
    {
        return IFILE_NOT_OK;
    }
}

int CFileMem::write(const void *buf, int size)
{
    if (m_mode.find('w') == std::string::npos &&
        m_mode.find('a') == std::string::npos)
        return IFILE_NOT_OK;
    if (size < 0)
        return IFILE_NOT_OK;
    append(buf, size);
    return IFILE_OK;
}

bool CFileMem::open(const std::string_view &, const std::string_view &mode)
{
    m_mode = mode;
    // Ruling 2026-12-23: 'w' follows the CFileWrap/fopen rules — truncate.
    // Stdio-faithful split: pure-write modes ('w', 'wb', 'w+') clear the
    // buffer; the 'r' family ("rw+" is the read-write extension, fopen's
    // closest is r+) and 'a' (append) preserve it.
    if (m_mode.find('w') != std::string::npos &&
        m_mode.find('r') == std::string::npos)
        m_buffer.clear();
    // audit FileMem L85 (append off-by-one): the cursor was placed on the
    // last existing byte (size() - 1), so the next append clobbered it —
    // position at the end instead
    if (m_mode.find('a') != std::string::npos)
        m_ptr = m_buffer.size();
    else
        m_ptr = 0;

    return m_mode.find('r') != std::string::npos ||
           m_mode.find('w') != std::string::npos ||
           m_mode.find('a') != std::string::npos;
}

bool CFileMem::close()
{
    // TODO:
    m_buffer.clear();
    m_ptr = 0;
    return true;
}

long CFileMem::getSize()
{
    return m_buffer.size();
}

bool CFileMem::seek(long p)
{
    if (p < 0)
        return false; // negative positions would index the buffer out of bounds
    m_ptr = p;
    return true;
}

long CFileMem::tell()
{
    return m_ptr;
}

bool CFileMem::operator>>(std::string &str)
{
    if (m_ptr + sizeof(uint8_t) > m_buffer.size())
        return false;
    size_t length = m_buffer[m_ptr];
    ++m_ptr;
    if (length == 0xff)
    {
        if (m_ptr + sizeof(uint16_t) > m_buffer.size())
            return false;
        memcpy(&length, &m_buffer[m_ptr], sizeof(uint16_t));
        m_ptr += sizeof(uint16_t);
        // implemented 32 bits version
        if (length == 0xffff)
        {
            if (m_ptr + sizeof(uint32_t) > m_buffer.size())
                return false;
            memcpy(&length, &m_buffer[m_ptr], sizeof(uint32_t));
            m_ptr += sizeof(uint32_t);
        }
    }
    // the declared payload must actually be in the buffer (BUG-C1); the
    // m_ptr > size test stops the size_t subtraction underflowing after a
    // legal past-EOF seek
    if (m_ptr > m_buffer.size() || length > m_buffer.size() - m_ptr)
        return false;
    str.resize(length);
    if (length != 0)
    {
        memcpy(str.data(), &m_buffer[m_ptr], length);
        m_ptr += length;
    }

    return true;
}

bool CFileMem::operator<<(const std::string_view &str)
{
    size_t length = str.length();
    if (length < 0xff)
    {
        // audit FileWrap L220 (shared pattern): width-exact locals —
        // append(&length, narrow) type-puns size_t; identical bytes on LE
        const uint8_t b = static_cast<uint8_t>(length);
        append(&b, sizeof(b));
    }
    else
    {
        const uint8_t t = 0xff;
        append(&t, sizeof(t));
        if (length >= 0xffff)
        {
            // implemented 32bits version
            const uint16_t t = 0xffff;
            append(&t, sizeof(t));
            const uint32_t d = static_cast<uint32_t>(length);
            append(&d, sizeof(d));
        }
        else
        {
            // 16 bits
            const uint16_t w = static_cast<uint16_t>(length);
            append(&w, sizeof(w));
        }
    }
    if (length != 0)
    {
        append(str.data(), length);
    }
    return true;
}

bool CFileMem::operator>>(bool &b)
{
    // audit FileMem L180 (shared pattern with FileWrap): a raw stream byte
    // is not a canonical bool representation — decode via uint8_t and
    // normalize; failure keeps b == false as before
    uint8_t v = 0;
    b = false;
    if (read(&v, 1) != IFILE_OK)
        return false;
    b = v != 0;
    return true;
}

bool CFileMem::operator<<(const bool b)
{
    return write(&b, 1);
}

bool CFileMem::operator+=(const std::string_view &str)
{
    return write(str.data(), str.size()); // return true;
}

bool CFileMem::operator+=(const char *s)
{
    return write(s, strlen(s));
}

const std::vector<uint8_t> &CFileMem::buffer()
{
    return m_buffer;
}

void CFileMem::replace(const uint8_t *buffer, size_t size)
{
    m_buffer.assign(buffer, buffer + size);
    m_ptr = 0;
}

bool CFileMem::flush()
{
    return true;
}

bool CFileMem::operator<<(const char *s)
{
    std::string_view sv(s);
    return *this << sv; // Delegate to string_view overload
}

const std::string_view CFileMem::mode()
{
    return m_mode;
}