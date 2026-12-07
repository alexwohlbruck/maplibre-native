#import <MapLibre.h>
#import <XCTest/XCTest.h>

@interface MLNMapViewVehiclePuckTests : XCTestCase
@end

@implementation MLNMapViewVehiclePuckTests

- (void)testPuckReadsBackAndTurnsOff {
    MLNMapView *mapView = [[MLNMapView alloc] initWithFrame:CGRectMake(0, 0, 64, 64)];
    XCTAssertNil(mapView.vehiclePuck);

    MLNVehiclePuck *puck = [[MLNVehiclePuck alloc] initWithModel:MLNVehicleModelPickup
                                                           color:[UIColor redColor]
                                                      coordinate:CLLocationCoordinate2DMake(40.73, -73.99)
                                                       direction:215];
    puck.lift = 6;
    mapView.vehiclePuck = puck;
    XCTAssertEqualObjects(mapView.vehiclePuck, puck);
    XCTAssertEqual(mapView.vehiclePuck.model, MLNVehicleModelPickup);
    XCTAssertEqualWithAccuracy(mapView.vehiclePuck.direction, 215, 1e-9);
    XCTAssertEqualWithAccuracy(mapView.vehiclePuck.lift, 6, 1e-9);
    XCTAssertNil(mapView.vehiclePuck.elevation);

    puck.elevation = @12.5;
    XCTAssertNotEqualObjects(mapView.vehiclePuck, puck);
    mapView.vehiclePuck = puck;
    XCTAssertEqualObjects(mapView.vehiclePuck.elevation, @12.5);

    mapView.vehiclePuck = nil;
    XCTAssertNil(mapView.vehiclePuck);
}

@end
