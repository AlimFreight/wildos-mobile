// SPDX-License-Identifier: MIT
/*
 * Link-time stand-in for the phone's libbinder_ndk.so, so the bridge builds
 * without any of Google's files. The NDK's own libbinder_ndk stub lacks the
 * platform calls the bridge needs (AServiceManager_*, ABinderProcess_*,
 * AIBinder_markVintfStability), so this one names every symbol the bridge
 * takes from the library. It is never installed: at run time the bionic
 * linker loads the real library from the extracted image, found by soname.
 * The bodies are never run; they only give the linker a definition.
 */

#define STUB(name) void name(void); void name(void) {}

STUB(ABinderProcess_setThreadPoolMaxThreadCount)
STUB(ABinderProcess_startThreadPool)
STUB(AIBinder_Class_define)
STUB(AIBinder_associateClass)
STUB(AIBinder_decStrong)
STUB(AIBinder_markVintfStability)
STUB(AIBinder_new)
STUB(AIBinder_prepareTransaction)
STUB(AIBinder_transact)
STUB(AParcel_delete)
STUB(AParcel_getDataPosition)
STUB(AParcel_getDataSize)
STUB(AParcel_readByteArray)
STUB(AParcel_readInt32)
STUB(AParcel_readInt64)
STUB(AParcel_readStatusHeader)
STUB(AParcel_readStrongBinder)
STUB(AParcel_setDataPosition)
STUB(AParcel_writeBool)
STUB(AParcel_writeByteArray)
STUB(AParcel_writeFloat)
STUB(AParcel_writeInt32)
STUB(AParcel_writeInt32Array)
STUB(AParcel_writeInt64)
STUB(AParcel_writeStatusHeader)
STUB(AParcel_writeString)
STUB(AParcel_writeStrongBinder)
STUB(AServiceManager_waitForService)
STUB(AStatus_delete)
STUB(AStatus_deleteDescription)
STUB(AStatus_getDescription)
STUB(AStatus_getServiceSpecificError)
STUB(AStatus_isOk)
STUB(AStatus_newOk)
