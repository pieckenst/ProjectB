#pragma once
#include "Commandlets/Commandlet.h"
#include "PBGenerateLabsCommandlet.generated.h"

UCLASS()
class UPBGenerateLabsCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	UPBGenerateLabsCommandlet();
	virtual int32 Main(const FString& Params) override;
};
