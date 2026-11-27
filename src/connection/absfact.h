#ifndef __CF_H__
#define __CF_H__

#include "core/tora_export.h"
#include "core/toconnectionprovider.h"
#include "core/tofactory.h"

class toConnectionProvider; // See toconnectionprovider.h

/** Declare datatype for Connection provider factory */
typedef toGenericFactory<toConnectionProvider, std::string, toConnectionProviderFinder::ConnectionProvirerParams const&> ConnectionProvirerFact;
/** This singleton represents the only instance of the factory */
class TORA_EXPORT  ConnectionProvirerFactory: public toSingleton<ConnectionProvirerFact> {};

#endif
