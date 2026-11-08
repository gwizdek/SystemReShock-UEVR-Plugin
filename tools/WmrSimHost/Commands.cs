using System;
using System.Collections.Generic;
using Microsoft.PerceptionSimulation;

namespace WmrSimHost
{
    // One handler per command name. Every handler runs on the host's main thread and returns the
    // object that becomes the reply's "result". Angles are degrees in commands and replies.
    internal sealed class Commands
    {
        private const float DegToRad = (float)(Math.PI / 180.0);

        private readonly SimulationSession _session;
        private readonly TimedActions _timed;
        private readonly Dictionary<string, Func<JsonArgs, object>> _handlers;

        public bool ShutdownRequested { get; private set; }

        public Commands(SimulationSession session, TimedActions timed)
        {
            _session = session;
            _timed = timed;
            _handlers = new Dictionary<string, Func<JsonArgs, object>>(StringComparer.OrdinalIgnoreCase)
            {
                ["status"] = _ => Status(),
                ["stick"] = Stick,
                ["touchpad"] = Touchpad,
                ["button"] = Button,
                ["analog"] = Analog,
                ["tracking"] = Tracking,
                ["pose"] = Pose,
                ["head"] = Head,
                ["turn"] = Turn,
                ["move"] = Move,
                ["release"] = Release,
                ["device"] = Device,
                ["shutdown"] = _ => { ShutdownRequested = true; return "stopping"; },
            };
        }

        public object Execute(JsonArgs args)
        {
            string name = args.Required("cmd");
            if (!_handlers.TryGetValue(name, out var handler))
                throw new ArgumentException("unknown cmd: " + name + ". Known: " + string.Join(", ", _handlers.Keys));
            return handler(args);
        }

        // {"cmd":"device","user_present":true,"head_tracker":"default"}; both fields are optional.
        // head_tracker is "default", "orientation" or "position".
        private object Device(JsonArgs args)
        {
            if (args.Has("user_present")) _session.Device.IsUserPresent = args.Bool("user_present");
            if (args.Has("head_tracker"))
                _session.Device.HeadTracker.HeadTrackerMode =
                    (HeadTrackerMode)Enum.Parse(typeof(HeadTrackerMode), args.Required("head_tracker"), true);
            return DeviceStatus();
        }

        private object DeviceStatus() => new Dictionary<string, object>
        {
            ["user_present"] = _session.Device.IsUserPresent,
            ["head_tracker"] = _session.Device.HeadTracker.HeadTrackerMode.ToString().ToLowerInvariant(),
        };

        private object Status() => new Dictionary<string, object>
        {
            ["headset"] = _session.HeadsetId,
            ["device"] = DeviceStatus(),
            ["body"] = new Dictionary<string, object>
            {
                ["position"] = Array(_session.Human.WorldPosition),
                ["direction"] = _session.Human.Direction / DegToRad,
            },
            ["head"] = Angles(_session.Human.Head.Rotation),
            ["left"] = ControllerStatus(_session.Controller("left")),
            ["right"] = ControllerStatus(_session.Controller("right")),
        };

        private static object ControllerStatus(ISimulatedSixDofController3 c) => new Dictionary<string, object>
        {
            ["tracking"] = ControllerInput.StateName(c.Status),
            ["position"] = Array(c.Position),
            ["rotation"] = Angles(c.Orientation),
        };

        // {"cmd":"stick","hand":"left","x":0,"y":1,"ms":2000}; without "ms" the stick stays put.
        private object Stick(JsonArgs args)
        {
            var c = _session.Controller(args.Required("hand"));
            c.SetThumbstickPosition(args.Float("x"), args.Float("y"));
            Later(args, () => c.SetThumbstickPosition(0f, 0f));
            return "ok";
        }

        // {"cmd":"touchpad","hand":"right","x":0,"y":0.8,"press":true,"ms":300}: touches the pad at
        // x, y (-1 to 1) and, with "press", clicks it there. After "ms" the finger lifts.
        private object Touchpad(JsonArgs args)
        {
            var c = _session.Controller(args.Required("hand"));
            bool press = args.Bool("press", false);
            c.SetTouchpadPosition(args.Float("x"), args.Float("y"));
            c.PressButton(SimulatedSixDofControllerButton.TouchpadTouch);
            if (press) c.PressButton(SimulatedSixDofControllerButton.TouchpadPress);
            Later(args, () => LiftTouchpad(c));
            return "ok";
        }

        private static void LiftTouchpad(ISimulatedSixDofController3 c)
        {
            c.ReleaseButton(SimulatedSixDofControllerButton.TouchpadPress);
            c.ReleaseButton(SimulatedSixDofControllerButton.TouchpadTouch);
            c.SetTouchpadPosition(0f, 0f);
        }

        // {"cmd":"button","hand":"right","button":"grip","down":true,"ms":300}
        private object Button(JsonArgs args)
        {
            var c = _session.Controller(args.Required("hand"));
            var button = ControllerInput.Button(args.Required("button"));
            if (args.Bool("down", true)) c.PressButton(button); else c.ReleaseButton(button);
            Later(args, () => c.ReleaseButton(button));
            return "ok";
        }

        // {"cmd":"analog","hand":"right","button":"trigger","value":0.6,"ms":500}
        private object Analog(JsonArgs args)
        {
            var c = _session.Controller(args.Required("hand"));
            var button = ControllerInput.Button(args.Required("button"));
            c.SetAnalogButtonPosition(button, args.Float("value"));
            Later(args, () => c.SetAnalogButtonPosition(button, 0f));
            return "ok";
        }

        // {"cmd":"tracking","hand":"right","state":"lost"}; "tracked", "lost" or "off".
        private object Tracking(JsonArgs args)
        {
            _session.Controller(args.Required("hand")).Status = ControllerInput.State(args.Required("state"));
            return "ok";
        }

        // {"cmd":"pose","hand":"right","position":[0.2,1.3,-0.4],"rotation":[yaw,pitch,roll]}
        // Position is in meters relative to the simulated body; both fields are optional.
        private object Pose(JsonArgs args)
        {
            var c = _session.Controller(args.Required("hand"));
            if (args.Has("position")) c.Position = Vector(args.Floats("position", 3));
            if (args.Has("rotation")) c.Orientation = Rotation(args.Floats("rotation", 3));
            return ControllerStatus(c);
        }

        // {"cmd":"head","rotation":[yaw,pitch,roll]} relative to the body. A positive yaw raises the
        // game's yaw by the same amount.
        private object Head(JsonArgs args)
        {
            _session.Human.Head.Rotation = Rotation(args.Floats("rotation", 3));
            return Angles(_session.Human.Head.Rotation);
        }

        // {"cmd":"turn","degrees":90} turns the simulated body. A positive angle raises the game's
        // yaw by the same amount (measured in game with UEVR in HMD aim mode).
        private object Turn(JsonArgs args)
        {
            _session.Human.Rotate(args.Float("degrees") * DegToRad);
            return _session.Human.Direction / DegToRad;
        }

        // {"cmd":"move","offset":[x,y,z]} walks the simulated body, in meters, relative to its facing.
        private object Move(JsonArgs args)
        {
            _session.Human.Move(Vector(args.Floats("offset", 3)));
            return Array(_session.Human.WorldPosition);
        }

        // {"cmd":"release","hand":"right"}: stick to center, all buttons and analog values up.
        // Without "hand" both controllers are released.
        private object Release(JsonArgs args)
        {
            string hand = args.String("hand");
            foreach (string h in hand == null ? new[] { "left", "right" } : new[] { hand })
                ReleaseController(_session.Controller(h));
            return "ok";
        }

        private static void ReleaseController(ISimulatedSixDofController3 c)
        {
            c.SetThumbstickPosition(0f, 0f);
            c.SetTouchpadPosition(0f, 0f);
            foreach (string name in ControllerInput.ButtonNames)
                c.ReleaseButton(ControllerInput.Button(name));
            c.SetAnalogButtonPosition(SimulatedSixDofControllerButton.Select, 0f);
            c.SetAnalogButtonPosition(SimulatedSixDofControllerButton.Grip, 0f);
        }

        private void Later(JsonArgs args, Action undo)
        {
            if (args.Has("ms")) _timed.After((int)args.Float("ms"), undo);
        }

        private static Vector3 Vector(float[] v) => new Vector3(v[0], v[1], v[2]);

        private static Rotation3 Rotation(float[] yawPitchRoll) => new Rotation3
        {
            Yaw = yawPitchRoll[0] * DegToRad,
            Pitch = yawPitchRoll[1] * DegToRad,
            Roll = yawPitchRoll[2] * DegToRad,
        };

        private static float[] Array(Vector3 v) => new[] { v.X, v.Y, v.Z };

        private static float[] Angles(Rotation3 r) => new[] { r.Yaw / DegToRad, r.Pitch / DegToRad, r.Roll / DegToRad };
    }
}
