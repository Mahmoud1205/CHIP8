#include "emu.h"

#include <SDL2/SDL.h>

#define RAM_SIZE				SIZE_KB(4)
#define USER_CODE_START_ADDR	0x200
#define USER_CODE_END_ADDR		0xFFF
#define USER_CODE_MAX_SIZE		(USER_CODE_END_ADDR - USER_CODE_START_ADDR)
#define DISPLAY_WIDTH			64
#define DISPLAY_HEIGHT			32

u8				gV[16] = { 0 };
u16				gI = 0;
u16				gPC = 0;
u8				gSP = 0;
u8				gDT = 0;
u8				gST = 0;

u8				gRAM[RAM_SIZE] = { 0 };
u8				gDisplay[DISPLAY_WIDTH * DISPLAY_HEIGHT] = { 0 }; // TODO: bitset
u16				gStack[16] = { 0 };
bool			gIsRunning = false;

SDL_Window*		gWin = NULL;
SDL_Renderer*	gRenderer = NULL;

const u8 kDefaultFont[] = {
	0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
	0x20, 0x60, 0x20, 0x20, 0x70, // 1
	0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
	0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
	0x90, 0x90, 0xF0, 0x10, 0x10, // 4
	0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
	0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
	0xF0, 0x10, 0x20, 0x40, 0x40, // 7
	0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
	0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
	0xF0, 0x90, 0xF0, 0x90, 0x90, // A
	0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
	0xF0, 0x80, 0x80, 0x80, 0xF0, // C
	0xE0, 0x90, 0x90, 0x90, 0xE0, // D
	0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
	0xF0, 0x80, 0xF0, 0x80, 0x80, // F
};

bool initSystem(const char* inRomPath)
{
	FILE* romFD = fopen(inRomPath, "rb");
	if (!romFD)
	{
		printf("Error: Failed to open ROM at '%s'\n", inRomPath);
		return false;
	}

	fseek(romFD, 0, SEEK_END);
	usize romSize = (usize)ftell(romFD);
	fseek(romFD, 0, SEEK_SET);

	if (romSize > USER_CODE_MAX_SIZE)
	{
		printf("Error: ROM size %zu bytes is too big for CHIP-8.", romSize);
		fclose(romFD);
		return false;
	}

	if (fread(gRAM + USER_CODE_START_ADDR, 1, romSize, romFD) != romSize)
	{
		printf("Error: Failed to read %zu bytes from ROM.\n", romSize);
		fclose(romFD);
		return false;
	}

	fclose(romFD);

	memcpy(gRAM, kDefaultFont, sizeof(kDefaultFont));

	return true;
}

bool emuStartUp(const char* inRomPath)
{
	if (!initSystem(inRomPath))
		return false;

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0)
	{
		printf("Error: Failed to initialize SDL: '%s'\n", SDL_GetError());
		return false;
	}

	gWin = SDL_CreateWindow(
		"CHIP-8",
		SDL_WINDOWPOS_UNDEFINED,
		SDL_WINDOWPOS_UNDEFINED,
		DISPLAY_WIDTH  * 6,
		DISPLAY_HEIGHT * 6,
		SDL_WINDOW_SHOWN
	);
	if (!gWin)
	{
		printf("Error: Failed to create SDL window: '%s'\n", SDL_GetError());
		return false;
	}

	gRenderer = SDL_CreateRenderer(gWin, -1, SDL_RENDERER_ACCELERATED);
	if (!gRenderer)
	{
		printf("Error: Failed to create SDL renderer: '%s'\n", SDL_GetError());
		SDL_DestroyWindow(gWin);
		SDL_Quit();
		return false;
	}

	SDL_RenderSetLogicalSize(gRenderer, DISPLAY_WIDTH, DISPLAY_HEIGHT);

	gPC = USER_CODE_START_ADDR;
	gIsRunning = true;

	return true;
}

void emuShutDown()
{
	SDL_DestroyRenderer(gRenderer);
	SDL_DestroyWindow(gWin);
	SDL_Quit();
}

void emuRun()
{
	while (gIsRunning)
	{
		// handle SDL
		SDL_Event evt;
		while (SDL_PollEvent(&evt))
		{
			if (evt.type == SDL_QUIT)
			{
				gIsRunning = false;
				break;
			}
		}

		SDL_SetRenderDrawColor(gRenderer, 0, 0, 0, 255);
		SDL_RenderClear(gRenderer);
		SDL_SetRenderDrawColor(gRenderer, 255, 255, 255, 255);

		// fetch & decode
		// merge 2 half instructions from RAM into full u16 instruction
		u8  hinst0 = gRAM[gPC + 0];
		u8  hinst1 = gRAM[gPC + 1];
		u16	inst = (((u16)hinst0) << 8) | (u16)hinst1;

		u16	nnn = inst & 0x0FFF;
		u8	n = inst & 0x000F;
		u8	x = (inst & 0x0F00) >> 8;
		u8	y = (inst & 0x00F0) >> 4;
		u8	kk = inst & 0x00FF;

		bool pcUpdated = false;

		switch (inst & 0xF000)
		{
		case 0x0000:
			switch (nnn)
			{
			case 0x00E0: // CLS
				for (u32 i = 0; i < 64 * 32; i++)
					gDisplay[i] = 0;
				break;

			case 0x00EE: // RET
			{
				gPC = gStack[gSP--];
				pcUpdated = true;
				break;
			}

			default: // 0nnn - SYS addr
				// ignore
				break;
			}
			break;

		case 0x1000: // 1nnn - JP addr
			gPC = nnn;
			pcUpdated = true;
			break;

		case 0x2000: // 2nnn - CALL addr
			gStack[++gSP] = gPC + 2;
			gPC = nnn;
			pcUpdated = true;
			break;

		case 0x3000: // 3xkk - SE Vx, byte
			if (gV[x] == kk)
				gPC += 2;
			break;

		case 0x4000: // 4xkk - SNE Vx, byte
			if (gV[x] != kk)
				gPC += 2;
			break;

		case 0x5000: // 5xy0 - SE Vx, Vy
			if (gV[x] == gV[y])
				gPC += 2;
			break;

		case 0x6000: // 6xkk - LD Vx, byte
			gV[x] = kk;
			break;

		case 0x7000: // 7xkk - ADD Vx, byte
			gV[x] += kk;
			break;

		case 0x8000:
			switch (n)
			{
			case 0x0: // 8xy0 - LD Vx, Vy
				gV[x] = gV[y];
				break;

			case 0x1: // 8xy1 - OR Vx, Vy
				gV[x] |= gV[y];
				break;

			case 0x2: // 8xy2 - AND Vx, Vy
				gV[x] &= gV[y];
				break;

			case 0x3: // 8xy3 - XOR Vx, Vy
				gV[x] ^= gV[y];
				break;

			case 0x4: // 8xy4 - ADD Vx, Vy
			{
				u16 tmp = (u16)gV[x] + (u16)gV[y];
				gV[0xF] = (tmp > 0xFF);
				gV[x] = (u8)tmp;
				break;
			}

			case 0x5: // 8xy5 - SUB Vx, Vy
				gV[x] -= gV[y];
				gV[0xF] = (gV[x] > gV[y]);
				break;

			case 0x6: // 8xy6 - SHR Vx, {, Vy}
				gV[0xF] = (gV[x] & 0x01);
				gV[x] = gV[x] >> 1;
				break;

			case 0x7: // 8xy7 - SUBN Vx, Vy
				gV[x] = gV[y] - gV[x];
				gV[0xF] = (gV[y] > gV[x]);
				break;

			case 0xE: // 8xyE - SHL Vx, {, Vy}
				gV[0xF] = (gV[x] & 0x80) >> 7;
				gV[x] = gV[x] << 1;
				break;

			default:
				// ASSERT(0, "UNIMPLEMENTED INSTRUCTION");
				break;
			}
			break;

		case 0x9000: // 9xy0 - SNE Vx, Vy
			if (gV[x] != gV[y])
				gPC += 2;
			break;

		case 0xA000: // Annn - LD I, addr
			gI = nnn;
			break;

		case 0xB000: // Bnnn - JP V0, addr
			gPC = gV[0] + nnn;
			pcUpdated = true;
			break;

		case 0xC000: // Cxkk - RND Vx, byte
			// TODO: replace 7 with real random number
			eputs("WARN: Cxkk is half implemented");
			gV[x] = 7 & kk;
			break;

		case 0xD000: // Dxyn - DRW Vx, Vy, numBytes
			u16 spriteAddr = gI;
			bool collision = false;
			for (u32 i = 0; i < n; i++)
			{
				u8 row = gRAM[spriteAddr + i];
				for (u32 b = 0; b < 8; b++)
				{
					u32 dX = (gV[x] + b) % DISPLAY_WIDTH;
					u32 dY = (gV[y] + i) % DISPLAY_HEIGHT;
					u8* pixel = &gDisplay[dY * DISPLAY_WIDTH + dX];

					bool spritePixel = (row & (0x80 >> b));
					if (spritePixel && *pixel)
						collision = true;
					
					*pixel ^= spritePixel;
				}
			}

			gV[0xF] = collision;
			break;

		case 0xE000:
			switch (kk)
			{
			case 0x9E: // Ex9E - SKP Vx
				// TODO: implement
				eputs("WARN: Ex9E is not implemented");
				break;

			case 0xA1: // ExA1 - SKNP Vx
				// TODO: implement
				eputs("WARN: ExA1 is not implemented");
				break;

			default:
				// ASSERT(0, "UNIMPLEMENTED INSTRUCTION");
				break;
			}
			break;

		case 0xF000:
			switch (kk)
			{
			case 0x07: // Fx07 - LD, Vx, DT
				gV[x] = gDT;
				break;

			case 0x0A: // Fx0A - LD Vx, K
				// TODO: implement
				eputs("WARN: Fx0A is not implemented");
				break;

			case 0x15: // Fx15 - LD DT, Vx
				gDT = gV[x];
				break;

			case 0x18: // Fx18 - LD ST, Vx
				gST = gV[x];
				break;

			case 0x1E: // Fx1E - ADD I, Vx
				gI += gV[x];
				break;

			case 0x29: // Fx29 - LD F, Vx
				// TODO: implement
				eputs("WARN: Fx29 is not implemented");
				break;

			case 0x33: // Fx33 - LD B, Vx
				// TODO: implement
				eputs("WARN: Fx33 is not implemented");
				break;

			case 0x55: // Fx55 - LD [I], Vx
				memcpy(gRAM + gI, gV, x + 1);
				break;

			case 0x65: // Fx65 - LD Vx, [I]
				memcpy(gV, gRAM + gI, x + 1);
				break;

			default:
				// ASSERT(0, "UNIMPLEMENTED INSTRUCTION");
				break;
			}
			break;

		default:
			// ASSERT(0, "UNIMPLEMENTED INSTRUCTION");
			break;
		}

		if (!pcUpdated)
			gPC += 2;

		for (u32 dY = 0; dY < DISPLAY_HEIGHT; dY++)
			for (u32 dX = 0; dX < DISPLAY_WIDTH; dX++)
				if (gDisplay[dY * DISPLAY_WIDTH + dX])
					SDL_RenderDrawPoint(gRenderer, dX, dY);

		SDL_RenderPresent(gRenderer);
	}
}
