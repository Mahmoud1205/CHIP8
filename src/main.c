#include <defines.h>
#include <stdio.h>
#include "emu.h"

i32 main(i32 argc, char** argv)
{
	if (argc != 2)
	{
		printf("Usage: %s <ROM FILE PATH>\n", argv[0]);
		return 1;
	}
	
	const char* romPath = argv[1];

	puts("Emulator is starting..");
	if (!emuStartUp(romPath))
	{
		printf("Error: Failed to start emulator.");
		return 1;
	}

	emuRun();
	emuShutDown();

	return 0;
}
