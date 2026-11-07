using System;
using Microsoft.PerceptionSimulation;

namespace WmrSimHost
{
    // Owns one simulated Windows Mixed Reality headset and its two 6-DOF controllers.
    //
    // A simulated headset belongs to the process that installed it: it disappears when that
    // process exits, and an install from another process replaces it. So the host installs it
    // once, keeps it for its whole life, and is the only process that talks to the SDK.
    internal sealed class SimulationSession : IDisposable
    {
        private const string WmrPlatformId = "B1DE8CAA-898F-474F-811A-F041FE3FD40D";

        public string HeadsetId { get; }
        public ISimulatedHuman2 Human { get; }
        public ISimulatedDevice2 Device { get; }

        private SimulationSession(string headsetId, ISimulatedHuman2 human, ISimulatedDevice2 device)
        {
            HeadsetId = headsetId;
            Human = human;
            Device = device;
        }

        // The headset reports a user wearing it, as the Control app's "User is wearing the headset".
        public static SimulationSession Start()
        {
            string headsetId = PerceptionSimulationManager.InstallSimulatedHeadset(WmrPlatformId, string.Empty);
            ISimulationStreamSink sink = PerceptionSimulationManager.CreateControlStreamForDevice(headsetId);
            IPerceptionSimulationManager manager = PerceptionSimulationManager.CreatePerceptionSimulationManager(sink);
            var device = (ISimulatedDevice2)manager.Device;
            device.IsUserPresent = true;
            device.HeadTracker.HeadTrackerMode = HeadTrackerMode.Default;
            var human = (ISimulatedHuman2)manager.Human;
            human.LeftController.Status = SimulatedSixDofControllerStatus.Active;
            human.RightController.Status = SimulatedSixDofControllerStatus.Active;
            return new SimulationSession(headsetId, human, device);
        }

        public ISimulatedSixDofController3 Controller(string hand)
        {
            switch ((hand ?? string.Empty).ToLowerInvariant())
            {
                case "left": return (ISimulatedSixDofController3)Human.LeftController;
                case "right": return (ISimulatedSixDofController3)Human.RightController;
                default: throw new ArgumentException("hand must be \"left\" or \"right\"");
            }
        }

        public void Dispose()
        {
            try { PerceptionSimulationManager.RemoveSimulatedHeadset(HeadsetId); }
            catch (Exception e) { Console.WriteLine("remove headset: " + e.Message); }
        }
    }
}
