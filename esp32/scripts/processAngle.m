function outputAngleData = processAngle(rawAngleData)
% Processes the raw AS52600 angle data on the crank into the angle output
% on the lever
[m n] = size(rawAngleData);
outputAngleData = zeros(m, n);
for i = 1:m
    curr = rawAngleData(i, 2);
    outputAngleData(i, :) = [rawAngleData(i, 1) atand(1.5*cosd(curr)/(3.25-1.5*sind(curr)))];
end

end

