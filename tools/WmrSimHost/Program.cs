using System;

namespace WmrSimHost
{
    internal static class Program
    {
        private const string Usage =
            "usage:\n" +
            "  WmrSimHost run [seconds]   install the simulated headset and serve commands\n" +
            "                             (0 or no value = until shutdown or Ctrl+C)\n" +
            "  WmrSimHost send <json>     send one command to the running host and print the reply\n" +
            "See README.md for the commands.";

        private static int Main(string[] args)
        {
            if (args.Length >= 1 && args[0] == "run")
                return Host.Run(args.Length > 1 ? int.Parse(args[1]) : 0);
            if (args.Length >= 2 && args[0] == "send")
                return Send(string.Join(" ", args, 1, args.Length - 1));
            Console.WriteLine(Usage);
            return 2;
        }

        private static int Send(string json)
        {
            string reply = Pipe.Send(json);
            Console.WriteLine(reply);
            return reply.StartsWith("{\"ok\":true", StringComparison.Ordinal) ? 0 : 1;
        }
    }
}
