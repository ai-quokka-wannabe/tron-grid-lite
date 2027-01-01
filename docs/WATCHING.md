# A Program that only watches

Use `--watch` to give a learner eyes and ears without sending any `ACTIONS`. The
host rezzes one body and answers keepalives. Master Control still seats the body,
steps it and lets other bodies touch it. A User who wants a view without adding
a body can use [the spectator window](RUNNING_THE_GRID.md#2-the-window).

## Try the sample

Build the Grid with Link as in [Building](../README.md#building). The normal build
also puts the [C17 example](../examples/watcher.c) in `programs/` beside the executable.
The installed Grid leaves that directory for your own Programs. To try the example,
use the build tree. Start [Master Control](RUNNING_THE_GRID.md#1-the-world) in one
terminal, then run these commands from the Grid repository in another.

On Windows, with the MSVC preset, use

```powershell
.\build\windows-msvc\src\Debug\TronGridLite.exe --list-programs
.\build\windows-msvc\src\Debug\TronGridLite.exe 127.0.0.1:47000 --watch tgl_watcher --ticks 32
```

On Linux, with the GCC preset, use

```bash
./build/linux-x11-gcc/src/Debug/TronGridLite --list-programs
./build/linux-x11-gcc/src/Debug/TronGridLite 127.0.0.1:47000 --watch tgl_watcher --ticks 32
```

The listing suggests `--program` for every usable Program. Use `--watch` as printed
above. Running this example with `--program` sends a zero intent on every call.

The example needs a Vulkan device for sight. It opens no window or audio device.
If it received at least one tick, it prints the first and last world ticks on
leaving, with the two readings from the last tick. Both readings can be zero.

## Read the pair

In [`programTick`](../examples/watcher.c), read `senses->eyes` and `senses->ears`
together. Both come from the scene at `senses->tick`. The host waits for that
tick's rows, sounds and the body's letter before it calls the Program. The
example keeps the first eye's linear intensity and sums the first ear's energy
over all bands and delay bins. The current body has one sample per eye. Hearing
gives energy against delay and individual arrivals, without a speaker waveform.

The views expire when the call returns. Copy any values the learner will need
later and keep the callback short. `--ticks 32` counts 32 calls. The first tick
can be well above zero, and a slow learner may see gaps. Use the difference
between world ticks times `dt_seconds` for elapsed simulation time.

Leave `actions` untouched. In watch mode the host discards even a non-zero
request. The ordinary `--program` mode sends the Program's zeroes as an explicit
request to stop. See the [Program interface](PROGRAM_INTERFACE.md) for the ABI.
