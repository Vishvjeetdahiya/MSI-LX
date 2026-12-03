#ifndef READWRITE_H
#define READWRITE_H

#include <QByteArray>

class ReadWrite {
    using BYTE = unsigned char;
public:
    ReadWrite();
    QByteArray readFromFile() const;
    void writeToFile(int pos, BYTE value) const;
    bool isAcpiEc() const;
    bool isEcSys() const;
};

#endif
