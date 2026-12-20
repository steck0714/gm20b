/* SPDX-License-Identifier: GPL-2.0-only
 * SPDX-FileCopyrightText: 2026 steck0714
 * Author: steck0714 (dumped the GM20B registers and recorded the logs on a real Erista console)
 * UEFI (EDK II) front end.
 *   GM20B.efi [dry|go|info|falcon|dump|fecs|ring|mmio|survey|soc]      (default: dry, which changes nothing)
 * Log: \GM20B.txt on the volume the app was started from, flushed line by line.
 * Builds with tools/build-uefi.sh. Checked in QEMU only (it stops at WRONG_SOC); NOT RUN on a console. It mirrors
 * GpuPing.c (which did run on a console); the I2C logic is the shared tegra_i2c.c. */
#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include "gm20b_tool.h"
#include "tegra_i2c.h"

static EFI_FILE_PROTOCOL *mLog;
static EFI_TPL mOldTpl;
static t210_i2c mI2c;

static uint32_t Rd32(void *C, uint32_t A) { return MmioRead32(A); }
static void Wr32(void *C, uint32_t A, uint32_t V) { MmioWrite32(A, V); MemoryFence(); }
static void Delay(void *C, uint32_t Us) { gBS->Stall(Us); }
static void Lock(void *C) { mOldTpl = gBS->RaiseTPL(TPL_NOTIFY); }      /* keep the firmware's fan / PMIC timers off the bus */
static void Unlock(void *C) { gBS->RestoreTPL(mOldTpl); }
static int I2cRead(void *C, uint8_t D, uint8_t R, uint8_t *V) { return t210_i2c_read(&mI2c, D, R, V); }
static int I2cWrite(void *C, uint8_t D, uint8_t R, uint8_t V) { return t210_i2c_write(&mI2c, D, R, V); }

static void Log(void *C, const char *Msg, uint32_t V)
{
  CHAR8 Line[200];
  UINTN N;
  AsciiSPrint(Line, sizeof(Line), "%a : 0x%08x\r\n", Msg, V);
  N = AsciiStrLen(Line);
  Print(L"%a", Line);
  if (mLog) { mLog->Write(mLog, &N, Line); mLog->Flush(mLog); }
}

/* Argument = first word after the program name in LoadOptions (UCS-2). */
static int ModeFromOptions(EFI_LOADED_IMAGE_PROTOCOL *Li)
{
  CONST CHAR16 *S = Li->LoadOptions;
  UINTN N = Li->LoadOptionsSize / sizeof(CHAR16), I = 0, K = 0;
  CHAR8 Word[16];

  if (!S) return GM20B_MODE_DRY;
  while (I < N && S[I] && S[I] != L' ') I++;            /* skip the program name */
  while (I < N && S[I] == L' ') I++;
  while (I < N && S[I] && S[I] != L' ' && K < sizeof(Word) - 1) Word[K++] = (CHAR8)S[I++];
  Word[K] = 0;
  if (K == 0) return GM20B_MODE_DRY;
  return gm20b_mode_from_name((const char *)Word);
}

EFI_STATUS EFIAPI GpuPingMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *St)
{
  EFI_LOADED_IMAGE_PROTOCOL *Li;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
  EFI_FILE_PROTOCOL *Root = NULL;
  gm20b_io Io;
  uint32_t Boot0;
  gm20b_status R;
  int Mode;
  EFI_STATUS S = gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid, (VOID **)&Li);

  if (EFI_ERROR(S)) return S;
  /* before the log is touched: a typo must not delete the log of the previous run (it may name the step that hung) */
  Mode = ModeFromOptions(Li);
  if (Mode < 0) { Print(L"usage: GM20B.efi [dry|go|info|falcon|dump|fecs|ring|mmio|survey|soc]\n"); return EFI_INVALID_PARAMETER; }
  if (!EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) &&
      !EFI_ERROR(Fs->OpenVolume(Fs, &Root))) {
    if (!EFI_ERROR(Root->Open(Root, &mLog, L"\\GM20B.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog->Delete(mLog);
    if (EFI_ERROR(Root->Open(Root, &mLog, L"\\GM20B.txt", EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) mLog = NULL;
  }

  ZeroMem(&Io, sizeof Io);
  Io.ctx       = NULL;
  Io.read32    = Rd32;
  Io.write32   = Wr32;
  Io.i2c_read  = I2cRead;
  Io.i2c_write = I2cWrite;
  Io.delay_us  = Delay;
  Io.log       = Log;
  /* Lock/Unlock wrap ONE I2C transaction each (TPL_NOTIFY). File I/O in Log() must stay at a low TPL, so the run
   * itself is not locked. */
  t210_i2c_init(&mI2c, NULL, Rd32, Wr32, Delay, Lock, Unlock);

  Print(L"GM20B (%a)\n", gm20b_mode_name(Mode));
  R = gm20b_tool_run(&Io, Mode, &Boot0);       /* logs "RESULT: ..." with BOOT_0 itself */

  if (mLog) mLog->Close(mLog);
  if (Root) Root->Close(Root);
  return (R == GM20B_OK) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}
