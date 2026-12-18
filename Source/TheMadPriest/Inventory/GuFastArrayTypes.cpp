#include "Inventory/GuFastArrayTypes.h"
#include "Inventory/GuInventoryComponent.h"

void FGuInstanceNetItem::PostReplicatedAdd(const FGuInstanceFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

void FGuInstanceNetItem::PostReplicatedChange(const FGuInstanceFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

void FGuInstanceNetItem::PreReplicatedRemove(const FGuInstanceFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

bool FGuInstanceFastArray::NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams)
{
    return FastArrayDeltaSerialize<FGuInstanceNetItem, FGuInstanceFastArray>(Items, DeltaParams, *this);
}

void FGuInstanceFastArray::PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters&)
{
    if (bRefreshPending && IsValid(OwningComponent))
    {
        bRefreshPending = false;
        OwningComponent->OnGuInstancesChanged.Broadcast();
    }
}

void FGuInventorySlotItem::PostReplicatedAdd(const FGuInventoryFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

void FGuInventorySlotItem::PostReplicatedChange(const FGuInventoryFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

void FGuInventorySlotItem::PreReplicatedRemove(const FGuInventoryFastArray& Serializer)
{
    Serializer.QueueRefresh();
}

bool FGuInventoryFastArray::NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParams)
{
    return FastArrayDeltaSerialize<FGuInventorySlotItem, FGuInventoryFastArray>(Items, DeltaParams, *this);
}

void FGuInventoryFastArray::PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters&)
{
    if (bRefreshPending && IsValid(OwningComponent))
    {
        bRefreshPending = false;
        OwningComponent->OnInventoryItemsChanged.Broadcast();
    }
}
