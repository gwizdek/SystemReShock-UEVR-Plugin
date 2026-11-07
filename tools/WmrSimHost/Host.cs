using System;
using System.Diagnostics;
using System.Threading;

namespace WmrSimHost
{
    // The long-running process: owns the simulated headset, serves the pipe and runs every
    // command and timed action on its main thread until "shutdown", Ctrl+C or the time limit.
    internal static class Host
    {
        private const string MutexName = @"Local\WmrSimHost";
        private const int LoopTimeoutMs = 5;

        public static int Run(int maxSeconds)
        {
            using (var mutex = new Mutex(true, MutexName, out bool first))
            {
                if (!first)
                {
                    Console.WriteLine("WmrSimHost is already running.");
                    return 1;
                }
                using (var session = SimulationSession.Start())
                {
                    Console.WriteLine("headset: " + session.HeadsetId);
                    Serve(session, maxSeconds);
                }
                Console.WriteLine("stopped");
                return 0;
            }
        }

        private static void Serve(SimulationSession session, int maxSeconds)
        {
            var queue = new CommandQueue();
            var timed = new TimedActions();
            var commands = new Commands(session, timed);
            bool cancelled = false;
            Console.CancelKeyPress += (_, e) => { e.Cancel = true; cancelled = true; };
            Pipe.StartServer(queue);
            Console.WriteLine("ready on \\\\.\\pipe\\" + Pipe.Name);

            var clock = Stopwatch.StartNew();
            while (!cancelled && !commands.ShutdownRequested && !TimeIsUp(clock, maxSeconds))
            {
                if (queue.TryTake(out var pending, LoopTimeoutMs)) pending.Reply.SetResult(Execute(commands, pending.Json));
                timed.RunDue();
            }
        }

        private static bool TimeIsUp(Stopwatch clock, int maxSeconds) =>
            maxSeconds > 0 && clock.Elapsed.TotalSeconds >= maxSeconds;

        private static string Execute(Commands commands, string json)
        {
            try
            {
                return Reply.Ok(commands.Execute(JsonArgs.Parse(json)));
            }
            catch (Exception e)
            {
                return Reply.Error(e.Message);
            }
        }
    }
}
