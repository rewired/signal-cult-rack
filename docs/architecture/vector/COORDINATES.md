# Coordinates

Center the frame at (0,0). Positive X points right, positive Y up and positive Z toward the viewer.
Half the picture height is one unit on both axes. For aspect A = width / height and top-left image
coordinates (u,v), use x = (2u − 1)A and y = 1 − 2v. Sample at pixel centers. Convert texture
orientation exactly once at the adapter. Verify against Video Coordinates and Distance Field.

Use radians internally and degrees on the panel. Positive rotation is counterclockwise in scene space.
For column vectors apply T(position) T(pivot) R Shear Scale T(−pivot), then the parent transform.
Start orthographic at z = 0. At 1920 × 1080 a radius of 0.25 covers 135 pixels.
Test squares, portrait, landscape, mirrored axes and a 90 degree turn around an offset pivot.
