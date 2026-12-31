import { gdut } from '../../data/gdut.js';
import { installCampus } from './campuses/provider.js';
import { gdutCourtyards } from './campuses/gdut-courtyards.js';
import { gdutRegatta } from './campuses/gdut-regatta.js';

installCampus('gdut', gdut, layout=>{
  gdutCourtyards(layout);
  gdutRegatta(layout);
});
