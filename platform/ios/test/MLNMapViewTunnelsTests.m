#import <MapLibre.h>
#import <XCTest/XCTest.h>

@interface MLNMapViewTunnelsTests : XCTestCase <MLNMapViewDelegate>

@property (nonatomic) MLNMapView *mapView;
@property (nonatomic) XCTestExpectation *styleLoadingExpectation;

@end

@implementation MLNMapViewTunnelsTests

- (void)setUp {
    [super setUp];

    NSURL *styleURL = [[NSBundle bundleForClass:[self class]] URLForResource:@"one-liner" withExtension:@"json"];
    self.mapView = [[MLNMapView alloc] initWithFrame:CGRectMake(0, 0, 400, 400) styleURL:styleURL];
    self.mapView.delegate = self;

    if (!self.mapView.style) {
        _styleLoadingExpectation = [self expectationWithDescription:@"Map view should finish loading style."];
        [self waitForExpectationsWithTimeout:10 handler:nil];
    }
}

- (void)mapView:(MLNMapView *)mapView didFinishLoadingStyle:(MLNStyle *)style {
    [_styleLoadingExpectation fulfill];
}

- (void)tearDown {
    self.mapView = nil;
    [super tearDown];
}

- (MLNTunnelOptions *)options {
    MLNTunnelOptions *options =
        [[MLNTunnelOptions alloc] initWithTunnelCutsURLTemplate:@"https://example.com/tunnel_cuts/{z}/{x}/{y}"];
    options.surfaceColor = UIColor.redColor;
    return options;
}

- (void)addTerrain {
    MLNRasterDEMSource *dem = [[MLNRasterDEMSource alloc] initWithIdentifier:@"dem"
                                                            tileURLTemplates:@[ @"https://example.com/{z}/{x}/{y}.png" ]
                                                                     options:nil];
    [self.mapView.style addSource:dem];
    self.mapView.style.terrain = [[MLNTerrain alloc] initWithSourceIdentifier:@"dem"];
}

- (void)testTunnelsAreOffByDefault {
    XCTAssertNil(self.mapView.tunnels);
}

- (void)testTunnelsReadBack {
    self.mapView.tunnels = [self options];
    XCTAssertEqualObjects(self.mapView.tunnels.tunnelCutsURLTemplate, @"https://example.com/tunnel_cuts/{z}/{x}/{y}");
    XCTAssertNil(self.mapView.tunnels.beforeLayerIdentifier);
    XCTAssertTrue(self.mapView.tunnels.objectsDrawn);
    CGFloat red = 0, green = 0, blue = 0, alpha = 0;
    [self.mapView.tunnels.surfaceColor getRed:&red green:&green blue:&blue alpha:&alpha];
    XCTAssertEqual(red, 1);
    XCTAssertEqual(green, 0);
    XCTAssertNil(self.mapView.tunnels.concreteColor, @"a color left unset takes the style's");

    self.mapView.tunnels = nil;
    XCTAssertNil(self.mapView.tunnels);
}

- (void)testTunnelsAreDrawnOnlyOverTerrainAndWithObjects {
    self.mapView.tunnels = [self options];
    XCTAssertNil([self.mapView.style layerWithIdentifier:@"parchment-tunnels"], @"no terrain, no tunnels");

    [self addTerrain];
    self.mapView.tunnels = nil;
    self.mapView.tunnels = [self options];
    MLNStyleLayer *layer = [self.mapView.style layerWithIdentifier:@"parchment-tunnels"];
    XCTAssertNotNil(layer);
    XCTAssertTrue([self.mapView.style.layers containsObject:layer], @"the style's layers list it");
    XCTAssertNotNil([self.mapView.style sourceWithIdentifier:@"parchment:tunnel-cuts"]);

    MLNTunnelOptions *hidden = [self options];
    hidden.objectsDrawn = NO;
    self.mapView.tunnels = hidden;
    XCTAssertNil([self.mapView.style layerWithIdentifier:@"parchment-tunnels"]);
    XCTAssertNil([self.mapView.style sourceWithIdentifier:@"parchment:tunnel-cuts"]);
}

@end
