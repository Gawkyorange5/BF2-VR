// r165: XPack grapple's own standing hand/handle contact, measured offline.
// Row-vector BF2 transforms; meters. Controller grip maps to anatomical palm.
// Keep the authored wrist-to-handle transform; no guessed rotation/translation.
// DZB2's differently authored "grapplinghook" keeps its existing binding.
const Mat grappleWristFromPalm={{{0.176206195f,-0.203139404f,-0.963164451f,0.000000000f},{0.277565337f,0.949022566f,-0.149377550f,0.000000000f},{0.944409265f,-0.241019815f,0.223608112f,0.000000000f},{0.024000000f,0.093648207f,-0.011452710f,1.000000000f}}};
const Mat grappleWristFromItem={{{-0.267335090f,-0.910466123f,0.315568358f,0.000000000f},{0.961452011f,-0.273901610f,0.024247436f,0.000000000f},{0.064358212f,0.309886023f,0.948592996f,0.000000000f},{0.084676755f,-0.090340814f,0.006645625f,1.000000000f}}};
