using System;
using System.Collections.Generic;
using Microsoft.PerceptionSimulation;

namespace WmrSimHost
{
    // Names used in commands for the simulated controller's buttons and tracking states.
    internal static class ControllerInput
    {
        private static readonly Dictionary<string, SimulatedSixDofControllerButton> Buttons =
            new Dictionary<string, SimulatedSixDofControllerButton>(StringComparer.OrdinalIgnoreCase)
            {
                ["trigger"] = SimulatedSixDofControllerButton.Select,
                ["select"] = SimulatedSixDofControllerButton.Select,
                ["grip"] = SimulatedSixDofControllerButton.Grip,
                ["menu"] = SimulatedSixDofControllerButton.Menu,
                ["home"] = SimulatedSixDofControllerButton.Home,
                ["stick_click"] = SimulatedSixDofControllerButton.Thumbstick,
                ["touchpad_press"] = SimulatedSixDofControllerButton.TouchpadPress,
                ["touchpad_touch"] = SimulatedSixDofControllerButton.TouchpadTouch,
            };

        private static readonly Dictionary<string, SimulatedSixDofControllerStatus> States =
            new Dictionary<string, SimulatedSixDofControllerStatus>(StringComparer.OrdinalIgnoreCase)
            {
                ["tracked"] = SimulatedSixDofControllerStatus.Active,
                ["lost"] = SimulatedSixDofControllerStatus.TrackingLost,
                ["off"] = SimulatedSixDofControllerStatus.Off,
            };

        public static IEnumerable<string> ButtonNames => Buttons.Keys;

        public static SimulatedSixDofControllerButton Button(string name) =>
            Buttons.TryGetValue(name ?? string.Empty, out var button)
                ? button
                : throw new ArgumentException("unknown button: " + name + ". Known: " + string.Join(", ", Buttons.Keys));

        public static SimulatedSixDofControllerStatus State(string name) =>
            States.TryGetValue(name ?? string.Empty, out var state)
                ? state
                : throw new ArgumentException("tracking must be \"tracked\", \"lost\" or \"off\"");

        public static string StateName(SimulatedSixDofControllerStatus status)
        {
            foreach (var pair in States) if (pair.Value == status) return pair.Key;
            return status.ToString();
        }
    }
}
